#include "Boards/Board.h"
#include "Kernel/BootGuard.h"
#include "Utils/CelerSettings.h"
#include <nvs_flash.h>
#include <driver/ledc.h>
#include <driver/sdmmc_host.h>
#include <esp_lcd_panel_rgb.h>
#include <esp_lcd_panel_ops.h>
#include <esp_intr_alloc.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/semphr.h>
#include <hal/axi_icm_ll.h>
#include <hal/lcd_periph.h>
#include "Peripherals.h"
#include "Expansion.h"
#include <atomic>

namespace {
// A varredura e continua. O GDMA pode ter antecipado a leitura do quadro
// antigo no VSYNC. So o evento de troca de lista libera o buffer anterior.
constexpr uint32_t vsync = 1, switched = 2, present = 4;
constexpr uint32_t standbyPclk = 28000000;
std::atomic<bool> standby{false};
TaskHandle_t scanner;
void* backBuffer;
SemaphoreHandle_t presented;
volatile uint32_t underruns; // ISR e leitor no mesmo nucleo
struct PanelSetup {
    esp_lcd_rgb_panel_config_t config{};
    void* front = nullptr;
};

template<uint32_t event>
bool IRAM_ATTR signalPanel(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t*, void* ctx) {
    BaseType_t wake = pdFALSE;
    xTaskNotifyFromISR(static_cast<TaskHandle_t>(ctx), event, eSetBits, &wake);
    return wake == pdTRUE;
}

void IRAM_ATTR onUnderrun(void*) {
    underruns = underruns + 1; // esp_lcd limpa o status e emite o aviso
}

void scanPanel(void* arg) {
    auto& setup = *static_cast<PanelSetup*>(arg);
    uint32_t pclk = setup.config.timings.pclk_hz;
    uint32_t activePclk = pclk;
    esp_lcd_panel_handle_t lcd = nullptr;
    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&setup.config, &lcd));
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_get_frame_buffer(lcd, 2, &setup.front, &backBuffer));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(lcd));
    esp_lcd_rgb_panel_event_callbacks_t events = {};
    events.on_vsync = signalPanel<vsync>;
    events.on_frame_buf_complete = signalPanel<switched>;
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(lcd, &events, xTaskGetCurrentTaskHandle()));
    // O IDF 6.2 chama o ultimo observador compartilhado primeiro. Filtrar
    // na origem, sem consumir a interrupcao esperada pelo driver.
    int flags = ESP_INTR_FLAG_SHARED | ESP_INTR_FLAG_LOWMED;
#if CONFIG_LCD_RGB_ISR_IRAM_SAFE
    flags |= ESP_INTR_FLAG_IRAM;
#endif
    ESP_ERROR_CHECK(esp_intr_alloc_intrstatus(soc_lcd_rgb_signals[0].irq_id, flags,
        reinterpret_cast<uint32_t>(lcd_ll_get_interrupt_status_reg(LCD_LL_GET_HW(0))),
        LCD_LL_EVENT_UNDERRUN, onUnderrun, nullptr, nullptr));
    ESP_ERROR_CHECK(esp_lcd_panel_init(lcd));
    xSemaphoreGive(presented); // libera init(), nao acessar setup depois daqui
    const int64_t start = esp_timer_get_time();
    int64_t last = start, worst = 0, swapStart = 0;
    unsigned frames = 0, swaps = 0, timeouts = 0, handled = 0;
    for (;;) {
        uint32_t bits = 0;
        xTaskNotifyWait(0, UINT32_MAX, &bits, pdMS_TO_TICKS(75));
        const int64_t now = esp_timer_get_time();
        if (bits & vsync) {
            ++frames;
            if (now - last > worst) worst = now - last;
            last = now;
        }
        const unsigned errors = underruns;
        const bool timeout = !bits || (swapStart && !(bits & switched) && now - swapStart > 75000);
        if (timeout || errors != handled) {
            // O S31 nao tem esp_lcd_rgb_panel_restart. init() realinha
            // FIFO e GDMA no buffer selecionado pelo ultimo draw_bitmap.
            if (timeout) ++timeouts;
            if (errors != handled && pclk > standbyPclk) {
                activePclk = pclk = pclk > 34000000 ? 34000000 : standbyPclk;
                ESP_ERROR_CHECK(esp_lcd_rgb_panel_set_pclk(lcd, pclk));
            }
            handled = errors;
            ESP_ERROR_CHECK(esp_lcd_panel_init(lcd));
            ESP_LOGW("guition", "RGB realinhado, underruns=%u timeouts=%u pclk=%u",
                     handled, timeouts, unsigned(pclk));
            bits |= switched;
        }
        // Sem DISP no conector: manter o sinal RGB. So a task do painel
        // muda o divisor, no VSYNC, sem desfazer o recuo por underrun.
        const uint32_t target = standby.load() ? standbyPclk : activePclk;
        if ((bits & vsync) && pclk != target) {
            ESP_ERROR_CHECK(esp_lcd_rgb_panel_set_pclk(lcd, target));
            pclk = target;
            ESP_LOGI("guition", "RGB pclk solicitado=%u", unsigned(pclk));
        }
        if ((bits & switched) && swapStart) {
            ++swaps;
            swapStart = 0;
            xSemaphoreGive(presented);
        }
        if (bits & present) {
            ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(lcd, 0, 0, 1024, 600, backBuffer));
            swapStart = now;
        }
        if ((bits & vsync) && (frames == 80 || frames % 1000 == 0))
            ESP_LOGI("guition", "RGB vsync=%u trocas=%u timeouts=%u underruns=%u em %u ms, pior=%u us, CPU%d",
                     frames, swaps, timeouts, handled, unsigned((now - start) / 1000), unsigned(worst), xPortGetCoreID());
    }
}
}

// Guition JC1060F570C_I_W_Y, BSP guition_boards/jc1060f570c.
bool BoardDisplay::Panel::init(bool reset) {
    if (_lines_buffer) return true;
    PanelSetup setup;
    auto& c = setup.config;
    c.clk_src = LCD_CLK_SRC_DEFAULT;
    c.data_width = 16;
    c.in_color_format = LCD_COLOR_FMT_RGB565;
    c.out_color_format = LCD_COLOR_FMT_RGB565;
    c.num_fbs = 2;
    c.flags.refresh_on_demand = false;
    c.flags.fb_in_psram = true;
    c.dma_burst_size = 64;
    c.hsync_gpio_num = GPIO_NUM_44;
    c.vsync_gpio_num = GPIO_NUM_45;
    c.de_gpio_num = GPIO_NUM_43;
    c.pclk_gpio_num = GPIO_NUM_40;
    c.disp_gpio_num = GPIO_NUM_NC;
    constexpr int pins[] = {36,37,38,39,46,7,35,48,49,50,51,4,5,0,1,6};
    // LGFX grava RGB565 com bytes invertidos. Trocar as vias evita converter
    // 1,17 MiB por quadro e permite atualizar apenas as regioes sujas.
    for (int i = 0; i < 16; ++i) c.data_gpio_nums[i ^ 8] = gpio_num_t(pins[i]);
    auto& t = c.timings;
    // O painel inicia antes do filesystem. NVS e idempotente, sem apagar
    // configuracoes em caso de falha. O modo seguro sempre usa o BSP.
    const auto rate = !BootGuard::safeMode() && nvs_flash_init() == ESP_OK
                        ? CelerSettings::get("rgb_hz") : std::string{};
    // RGB565 de 16 bits: PCLK abaixo de 40 MHz. So o perfil de 60 Hz
    // encurta os intervalos inativos (39,6 MHz / 1080 / 610 = 60,11 Hz).
    const bool compact = rate == "60";
    t.pclk_hz = compact || rate == "46" ? 39600000 : 34000000;
    t.h_res = 1024;
    t.v_res = 600;
    t.hsync_pulse_width = compact ? 8 : 24;
    t.hsync_back_porch = compact ? 24 : 160;
    t.hsync_front_porch = compact ? 24 : 136;
    t.vsync_pulse_width = 1;
    t.vsync_back_porch = compact ? 6 : 23;
    t.vsync_front_porch = compact ? 3 : 11;
    ESP_LOGI("guition", "RGB perfil=%s pclk=%u", compact ? "60" : rate == "46" ? "46" : "BSP",
             unsigned(t.pclk_hz));
    t.flags.pclk_active_neg = true;
    // O LCD usa AXI-GDMA. Priorizar suas leituras sobre o DMA2D do compositor.
    axi_icm_ll_set_gdma_qos_arbiter_prio(0, 1);
    presented = xSemaphoreCreateBinary();
    if (!presented ||
        xTaskCreatePinnedToCore(scanPanel, "rgb", 5120, &setup, 18, &scanner,
                                portNUM_PROCESSORS - 1) != pdPASS) return false;
    xSemaphoreTake(presented, portMAX_DELAY);
    for (int y = 0; y < 600; ++y) lines[y] = static_cast<uint8_t*>(setup.front) + y * 2048;
    _lines_buffer = lines;
    BoardDisplay::initGraphics();
    setColorDepth(lgfx::color_depth_t::rgb565_2Byte);
    return Panel_FrameBufferBase::init(reset);
}

#if CONFIG_CELEROS_NATIVE_JOBS
namespace {
// A tarefa RGB le backBuffer ao receber a notificacao. Nao trocar esse
// ponteiro ate a confirmacao, mesmo que a tarefa ainda nao tenha acordado.
// Toda aquisicao do buffer pelo compositor passa por esta barreira.
void* pendingRelease = nullptr;
void finishSwap() {
    if (!pendingRelease) return;
    xSemaphoreTake(presented, portMAX_DELAY);
    backBuffer = pendingRelease;
    pendingRelease = nullptr;
}
}
void BoardDisplay::Panel::submit() {
    auto* next = static_cast<uint8_t*>(backBuffer);
    pendingRelease = framebuffer();
    xTaskNotify(scanner, present, eSetBits);
    // Leituras do painel ja podem observar o ultimo quadro completo.
    for (int row = 0; row < 600; ++row) lines[row] = next + row * 2048;
}
void BoardDisplay::submitBackFb() { panel.submit(); }
void BoardDisplay::finishBackFb() { finishSwap(); }
#endif

uint16_t* BoardDisplay::backFb() {
#if CONFIG_CELEROS_NATIVE_JOBS
    finishSwap();
#endif
    return getRotation() == 0 ? static_cast<uint16_t*>(backBuffer) : nullptr;
}

void BoardDisplay::Panel::swapBuffers() {
    auto* next = static_cast<uint8_t*>(backBuffer);
    auto* prev = framebuffer();
    // draw_bitmap sincroniza a cache. A tarefa RGB so sinaliza a liberacao
    // do quadro anterior em on_frame_buf_complete (troca de lista GDMA).
    xTaskNotify(scanner, present, eSetBits);
    xSemaphoreTake(presented, portMAX_DELAY);
    backBuffer = prev;
    for (int row = 0; row < 600; ++row) lines[row] = next + row * 2048;
}

void BoardDisplay::Panel::writeImage(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w,
                                     uint_fast16_t h, lgfx::pixelcopy_t* src, bool dma) {
#if CONFIG_CELEROS_NATIVE_JOBS
    finishSwap();
#endif
    // Quadros e faixas largas (arrasto): compor fora da varredura. O recorte
    // do LGFX so garante pixels de origem dentro da faixa, preservar o resto.
    if (!_internal_rotation && x == 0 && w == 1024 && h >= 300 && y + h <= 600 &&
        blit565(backBuffer, 1024, 600, x, y, w, h, src)) {
        auto* next = static_cast<uint8_t*>(backBuffer);
        auto* prev = framebuffer();
        if (y) preserveRows(next, prev, y);
        const unsigned end = y + h;
        if (end < 600) preserveRows(next + end * 2048, prev + end * 2048, 600 - end);
        swapBuffers();
        return;
    }
    if (_internal_rotation || !blit565(framebuffer(), 1024, 600, x, y, w, h, src))
        Panel_FrameBufferBase::writeImage(x, y, w, h, src, dma);
}

bool BoardDisplay::Light::init(uint8_t value) {
    ledc_timer_config_t timer = {};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.duty_resolution = LEDC_TIMER_10_BIT;
    timer.timer_num = LEDC_TIMER_3;
    timer.freq_hz = 20000;
    timer.clk_cfg = LEDC_USE_XTAL_CLK;  // 20 kHz independentes do DFS
    if (ledc_timer_config(&timer) != ESP_OK) return false;
    ledc_channel_config_t ch = {};
    ch.gpio_num = 52;
    ch.speed_mode = timer.speed_mode;
    ch.channel = LEDC_CHANNEL_7;
    ch.timer_sel = timer.timer_num;
    // 1024 ciclos em nivel alto a 100%, sem pulso baixo a cada periodo.
    ch.duty = value * 1024 / 255;
    return ledc_channel_config(&ch) == ESP_OK;
}

void BoardDisplay::Light::setBrightness(uint8_t value) {
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_7, value * 1024 / 255);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_7);
}

BoardDisplay::BoardDisplay() {
    auto c = panel.config();
    c.panel_width = c.memory_width = 1024;
    c.panel_height = c.memory_height = 600;
    c.bus_shared = false;
    panel.config(c);
    panel.light(&light);
    auto tc = touch.config();
    tc.x_min = tc.y_min = 0;
    tc.x_max = 1023;
    tc.y_max = 599;
    tc.pin_rst = tc.pin_int = -1;
    tc.pin_sda = 2;
    tc.pin_scl = 3;
    tc.bus_shared = false;
    touch.config(tc);
    panel.setTouch(&touch);
    setPanel(&panel);
}

namespace Board {
static BoardDisplay screen;

static void setupSd(int khz, sdmmc_host_t& host, sdmmc_slot_config_t& slot) {
    // IOMUX slot 0: CLK 24, CMD 25 e DAT0..3 em 20..23.
    host.slot = SDMMC_HOST_SLOT_0;
    host.max_freq_khz = khz;
    // Escritas longas em 4 bits/20 MHz travaram o cartao em DAT0
    // ocupado ate cortar a alimentacao. Usar SDR e um setor por bloco
    // temporario para nao disputar DMA com o RGB e o radio.
    host.flags &= ~(SDMMC_HOST_FLAG_8BIT | SDMMC_HOST_FLAG_4BIT | SDMMC_HOST_FLAG_DDR);
    host.unaligned_multi_block_rw_max_chunk_size = 1;
    slot.width = 1;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
}

static esp_err_t mountSd(int khz, const esp_vfs_fat_mount_config_t* cfg, sdmmc_card_t** card) {
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    setupSd(khz, host, slot);
    return esp_vfs_fat_sdmmc_mount("/sd", &host, &slot, cfg, card);
}

static esp_err_t rawSd(int khz, SdConfig::RawOperation run, void* ctx) {
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    setupSd(khz, host, slot);
    esp_err_t err = host.init();
    if (err != ESP_OK) return err;
    err = sdmmc_host_init_slot(host.slot, &slot);
    if (err == ESP_OK) {
        sdmmc_card_t card = {};
        err = sdmmc_card_init(&host, &card);
        if (err == ESP_OK) {
            err = run(&card, ctx);
            sdmmc_card_deinit(&card);
        }
    }
    sdmmc_host_deinit();
    return err;
}

static const BoardProfile board = {
    .id = "guition-s31",
    .otaChannel = "guition-s31",
    .name = "Guition JC1060F570C (ESP32-S31)",
    .sd = {.cs = -1, .sck = -1, .miso = -1, .mosi = -1, .freqKhz = 10000,
           .mountNative = mountSd, .rawNative = rawSd},
    .hasPsram = true,
    .backlightPwm = true,
    .capacitiveTouch = true,
    .speakerPin = -1,
    .rotation = 0,
    .led = {-1, -1, -1, false},
    .lightSensorPin = -1,
    .i2s = {.dout = 56, .bclk = 54, .lrc = 47},
    .relay = {},
    .servo = {},
    .mic = {.ws = 47, .bck = 54, .din = 16},
    .strips = {},
    .i2c = {.port = 0, .sda = 2, .scl = 3},
    .batteryPin = 57,
    .readRtc = Guition::readRtc,
    .writeRtc = Guition::writeRtc,
    .readBatteryMv = Guition::readBatteryMv,
    .readChargeState = Guition::readChargeState,
    .chargeDebug = Guition::batteryDebug,
    .buttonPin = 61,  // SW1 BOOT. SW3 vai direto ao KEY do IP5306.
    .screenSleep = []() { standby.store(true); },
    .screenWake = []() { standby.store(false); },
    .lcdStandby = true,
    .audioPaPin = 42,
    .audioCodecWake = Guition::audioOn,
    .audioCodecSleep = Guition::audioOff,
    .preferKokoro = true,
    .micCodecWake = []() { return Guition::audioOn(16000); },
    .micCodecSleep = Guition::audioOff,
    .watchGestures = true,
    .idleDfsMHz = 160,  // manter MEM_CLK a 160 MHz para o GDMA do RGB
    .gpioDeniedMask = UINT64_MAX,
    .startEthernet = Guition::startEthernet,
    .rs485 = Guition::rs485,
};

void init() {
    gpio_set_level(GPIO_NUM_42, 0);
    gpio_set_direction(GPIO_NUM_42, GPIO_MODE_OUTPUT);
    ESP_ERROR_CHECK(screen.init() ? ESP_OK : ESP_FAIL);
    screen.setSwapBytes(true);
    Guition::initBusDevices();
}
CelerDisplay& display() { return screen; }
const BoardProfile& profile() { return board; }
}
