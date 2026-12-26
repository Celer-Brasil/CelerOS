#pragma once
#include <driver/gpio.h>
#include <driver/uart.h>
#include <driver/usb_serial_jtag.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>
#include "Utils/CelerSettings.h"
#include "Battery.h"
#include <mutex>
#include <esp_adc/adc_oneshot.h>
#include <esp_adc/adc_cali_scheme.h>
#include <esp_eth.h>
#include <esp_eth_mac_esp.h>
#include "NetworkTypes.h"

namespace Guition {
// GPIO57 (R52/R57). O IP5306 nao tem barramento ligado ao S31.
struct BatterySample {
    const char* stage = "unidade";
    esp_err_t error = ESP_OK;
    int pinMv = 0;
    int loadedMv = 0;
    int cellMv = 0;
    int power = 0;
};

static esp_err_t sampleBattery(BatterySample& sample) {
    static adc_oneshot_unit_handle_t unit;
    static adc_cali_handle_t cal;
    constexpr auto channel = ADC_CHANNEL_7;
    if (!unit) {
        adc_oneshot_unit_init_cfg_t cfg = {};
        cfg.unit_id = ADC_UNIT_2;
        adc_oneshot_chan_cfg_t ch = {};
        ch.atten = ADC_ATTEN_DB_0;
        ch.bitwidth = ADC_BITWIDTH_DEFAULT;
        adc_cali_line_fitting_config_t line = {};
        line.unit_id = cfg.unit_id;
        line.atten = ch.atten;
        line.bitwidth = ch.bitwidth;
        esp_err_t err = adc_oneshot_new_unit(&cfg, &unit);
        if (err != ESP_OK) return err;
        sample.stage = "canal";
        err = adc_oneshot_config_channel(unit, channel, &ch);
        if (err == ESP_OK) {
            sample.stage = "calibracao";
            err = adc_cali_create_scheme_line_fitting(&line, &cal);
        }
        if (err != ESP_OK) {
            adc_oneshot_del_unit(unit);
            unit = nullptr;
            return err;
        }
    }
    // No S31 os bits brutos tem pesos calibrados. Converter CADA leitura
    // antes da media, pois a soma binaria perde os pesos dos bits.
    sample.stage = "leitura";
    auto average = [&](int& result) -> esp_err_t {
        int sum = 0;
        constexpr int count = 16;
        for (int i = 0; i < count; ++i) {
            int mv;
            esp_err_t err = adc_oneshot_get_calibrated_result(unit, cal, channel, &mv);
            if (err != ESP_OK) return err;
            sum += mv;
        }
        result = (sum + count/2) / count;
        return ESP_OK;
    };
    esp_err_t err = average(sample.pinMv);
    if (err != ESP_OK) return err;
    const auto ref = CelerSettings::get("bat_pd");
    if (sample.pinMv >= 1900 || (!ref.empty() && ref != "0")) {
        // Entrada saturada na bancada. A carga fraca reduz a tensao sem
        // acionar o pino como saida. Aguardar C61 e sempre soltar o pull.
        sample.stage = "pull-down";
        err = gpio_pulldown_en(GPIO_NUM_57);
        if (err != ESP_OK) return err;
        esp_rom_delay_us(2500);
        err = average(sample.loadedMv);
        const esp_err_t release = gpio_pulldown_dis(GPIO_NUM_57);
        if (release != ESP_OK) return release;
        if (err != ESP_OK) return err;
    }
    sample.cellMv = batteryCellMv(sample.pinMv, sample.loadedMv, ref.c_str());
    return ESP_OK;
}

// O shell e a UI podem consultar juntos. Limitar tambem as tentativas
// sem bateria e manter o diagnostico da ultima amostra invalida.
static BatterySample batterySample() {
    static std::mutex mutex;
    static BatterySample sample;
    static UsbDetection usb;
    static int64_t at = -1000000;
    std::lock_guard<std::mutex> lock(mutex);
    const int64_t now = esp_timer_get_time();
    if (now - at >= 1000000) {
        sample = {};
        sample.error = sampleBattery(sample);
        sample.power = usb.update(usb_serial_jtag_is_connected(),
                                  sample.error == ESP_OK ? sample.cellMv : -1);
        at = now;
    }
    return sample;
}

static int readChargeState() {
    return batterySample().power;
}

static bool readBatteryMv(int* mv) {
    auto sample = batterySample();
    if (sample.error != ESP_OK || sample.cellMv < 0) return false;
    *mv = sample.cellMv;
    return true;
}

static int batteryDebug(char* buf, size_t cap) {
    auto s = batterySample();
    if (s.error != ESP_OK)
        return snprintf(buf, cap, "ADC2 CH7 GPIO57: %s falhou (0x%x)\r\n", s.stage, unsigned(s.error));
    return snprintf(buf, cap,
        "IP5306 sem telemetria, ADC2 CH7 GPIO57: %d mV, PD %d mV%s\r\n"
        "USB: %s\r\n",
        s.pinMv, s.loadedMv, s.cellMv >= 0 ? "" :
        s.loadedMv ? " (ver cfg bat_pd: BAT_mV,PD_mV)" : " (fora da faixa)",
        s.power == 2 ? "host confirmado (SOF)" :
        s.power == 8 ? "possivel fonte externa (tensao alta)" : "sem host detectado");
}

// UART1, transceptor de direcao automatica. Sem argumento de dados so le.
static int rs485(int argc, char** argv, void (*print)(void*, const char*, ...), void* ctx) {
    uint8_t data[128];
    char* end = nullptr;
    long baud = argc >= 2 ? strtol(argv[1], &end, 10) : 0;
    size_t len = argc == 3 ? strlen(argv[2]) : 0;
    if (baud < 1200 || baud > 1000000 || *end || argc > 3 || len % 2 ||
        len > 2*sizeof(data) || (len && strspn(argv[2], "0123456789ABCDEFabcdef") != len)) {
        print(ctx, "uso: rs485 <1200..1000000> [hex sem espacos, ate 128 bytes]\r\n");
        return 2;
    }
    for (size_t i = 0; i < len; i += 2) {
        char pair[] = {argv[2][i], argv[2][i+1], 0};
        data[i/2] = strtoul(pair, nullptr, 16);
    }
    constexpr auto port = UART_NUM_1;
    uart_config_t cfg = {};
    cfg.baud_rate = baud;
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.source_clk = UART_SCLK_DEFAULT;
    if (uart_driver_install(port, 512, 0, 0, nullptr, 0) != ESP_OK) return 1;
    bool ok = uart_param_config(port, &cfg) == ESP_OK &&
              uart_set_pin(port, 14, 11, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) == ESP_OK;
    if (ok && len) {
        ok = uart_write_bytes(port, data, len/2) == int(len/2) &&
             uart_wait_tx_done(port, pdMS_TO_TICKS(1200)) == ESP_OK;
    }
    int n = ok ? uart_read_bytes(port, data, sizeof(data), pdMS_TO_TICKS(250)) : -1;
    uart_driver_delete(port);
    if (n < 0) return 1;
    print(ctx, "TX %u RX %d ", unsigned(len/2), n);
    for (int i = 0; i < n; ++i) print(ctx, "%02X", data[i]);
    print(ctx, "\r\n");
    return 0;
}

static void (*reportIp)(uint32_t);
static void linkEvent(void*, esp_event_base_t base, int32_t id, void* data) {
    if (base == IP_EVENT && id == IP_EVENT_ETH_GOT_IP)
        reportIp(static_cast<ip_event_got_ip_t*>(data)->ip_info.ip.addr);
    else if ((base == IP_EVENT && id == IP_EVENT_ETH_LOST_IP) ||
             (base == ETH_EVENT && id == ETHERNET_EVENT_DISCONNECTED))
        reportIp(0);
}

// IP101 em RMII, relogio externo de 50 MHz. O driver do IDF negocia
// pelo conjunto padrao de registradores IEEE 802.3 do PHY.
static void startEthernet(void (*notify)(uint32_t)) {
    if (reportIp || netCoreInit() != ESP_OK) return;
    eth_mac_config_t mc = ETH_MAC_DEFAULT_CONFIG();
    eth_esp32_emac_config_t c = ETH_ESP32_EMAC_DEFAULT_CONFIG();
    c.smi_gpio.mdc_num = 53;
    c.smi_gpio.mdio_num = 10;
    c.interface = EMAC_DATA_INTERFACE_RMII;
    c.clock_config.rmii.clock_mode = EMAC_CLK_EXT_IN;
    c.clock_config.rmii.clock_gpio = 13;
    auto& pins = c.emac_dataif_gpio.rmii;
    pins.tx_en_num = 12;
    pins.txd0_num = 8;
    pins.txd1_num = 9;
    pins.crs_dv_num = 15;
    pins.rxd0_num = 19;
    pins.rxd1_num = 18;
    eth_phy_config_t pc = ETH_PHY_DEFAULT_CONFIG();
    pc.reset_gpio_num = 17;
    // O PHY continua negociando sozinho. Sem cabo a espera sincrona
    // padrao do IDF atrasava a primeira tela em quatro segundos.
    pc.autonego_timeout_ms = 0;
    auto mac = esp_eth_mac_new_esp32(&c, &mc);
    auto phy = esp_eth_phy_new_generic(&pc);
    esp_eth_config_t cfg = ETH_DEFAULT_CONFIG(mac, phy);
    esp_eth_handle_t handle = nullptr;
    esp_netif_config_t nic = ESP_NETIF_DEFAULT_ETH();
    auto iface = esp_netif_new(&nic);
    esp_eth_netif_glue_handle_t glue = nullptr;
    if (mac && phy && iface && esp_eth_driver_install(&cfg, &handle) == ESP_OK) {
        glue = esp_eth_new_netif_glue(handle);
        reportIp = notify;
        if (glue && esp_netif_attach(iface, glue) == ESP_OK &&
            esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, linkEvent, nullptr) == ESP_OK &&
            esp_event_handler_register(ETH_EVENT, ETHERNET_EVENT_DISCONNECTED, linkEvent, nullptr) == ESP_OK &&
            esp_eth_start(handle) == ESP_OK) {
            ESP_LOGI("guition", "Ethernet RMII inicializada");
            return;
        }
        esp_event_handler_unregister(ETH_EVENT, ETHERNET_EVENT_DISCONNECTED, linkEvent);
        esp_event_handler_unregister(IP_EVENT, ESP_EVENT_ANY_ID, linkEvent);
        if (glue) esp_eth_del_netif_glue(glue);
        esp_eth_driver_uninstall(handle);
        reportIp = nullptr;
    }
    if (iface) esp_netif_destroy(iface);
    if (phy) phy->del(phy);
    if (mac) mac->del(mac);
    ESP_LOGW("guition", "Ethernet indisponivel");
}
}
