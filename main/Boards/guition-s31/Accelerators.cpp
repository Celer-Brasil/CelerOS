#include "BoardDisplay.h"
#include "../../../tools/native/common/celer_screen.h"
#include <driver/jpeg_decode.h>
#include <driver/ppa.h>
#include <esp_async_color_convert.h>
#include <esp_log.h>
#include <esp_memory_utils.h>
#include <cstdio>
#include <memory>

extern "C" void guition_fill_rows(uint16_t*, const uint16_t*, unsigned, unsigned, unsigned);

namespace {
ppa_client_handle_t fillEngine, scaleEngine;
async_color_convert_handle_t copyEngine;
constexpr unsigned minPixels = 8192;
constexpr unsigned lineSize = CONFIG_CACHE_L1_DCACHE_LINE_SIZE;

// As operacoes sao bloqueantes. O driver sincroniza as linhas de cache
// antes do DMA e devolve o buffer ao compositor somente ao terminar.
bool eligible(void* dst, unsigned stride, unsigned rows, unsigned w, unsigned h) {
    return w >= 64 && w * h >= minPixels && stride <= 1024 && rows <= 600 &&
           !(reinterpret_cast<uintptr_t>(dst) % lineSize) && esp_ptr_external_ram(dst);
}
}

void BoardDisplay::initGraphics() {
    ppa_client_config_t fill = {};
    fill.oper_type = PPA_OPERATION_FILL;
    // Rajadas curtas deixam espaco para as leituras continuas do RGB.
    fill.data_burst_length = PPA_DATA_BURST_LENGTH_16;
    async_color_convert_config_t copy = {};
    copy.backlog = 1;
    copy.dma_burst_size = 16;
    const auto a = ppa_register_client(&fill, &fillEngine);
    const auto b = esp_async_color_convert_install_dma2d(&copy, &copyEngine);
    ppa_client_config_t scale = {};
    scale.oper_type = PPA_OPERATION_SRM;
    scale.data_burst_length = PPA_DATA_BURST_LENGTH_16;
    const auto c = ppa_register_client(&scale, &scaleEngine);
    ESP_LOGI("guition", "PPA=%s DMA2D=%s SRM=%s", esp_err_to_name(a), esp_err_to_name(b), esp_err_to_name(c));
}

static bool fillPpa(void* dst, unsigned stride, unsigned rows, unsigned x, unsigned y,
                    unsigned w, unsigned h, uint32_t raw) {
    if (!fillEngine || !eligible(dst, stride, rows, w, h) || (stride * 2) % lineSize) return false;
    ppa_fill_oper_config_t op = {};
    op.out.buffer = dst;
    op.out.buffer_size = stride * rows * 2;
    op.out.pic_w = stride;
    op.out.pic_h = rows;
    op.out.block_offset_x = x;
    op.out.block_offset_y = y;
    op.out.fill_cm = PPA_FILL_COLOR_MODE_RGB565;
    op.fill_block_w = w;
    op.fill_block_h = h;
    // Mesmo com saida RGB565 o registrador de cor recebe ARGB8888.
    // Expandir a palavra ja permutada do LGFX, sem inverter os bytes de novo.
    op.fill_argb_color.a = 255;
    op.fill_argb_color.r = (raw >> 8) & 0xf8;
    op.fill_argb_color.g = (raw >> 3) & 0xfc;
    op.fill_argb_color.b = (raw << 3) & 0xf8;
    op.mode = PPA_TRANS_MODE_BLOCKING;
    return ppa_do_fill(fillEngine, &op) == ESP_OK;
}

unsigned BoardDisplay::videoCaps() {
    return (fillEngine ? CELER_VIDEO_FILL : 0) | (copyEngine ? CELER_VIDEO_COPY : 0) |
           (scaleEngine ? CELER_VIDEO_SCALE2 : 0);
}

bool BoardDisplay::videoTransfer(uint16_t* dst, unsigned stride, unsigned rows, unsigned x,
                                 unsigned y, const CelerVideoOp& op, const uint16_t* src) {
    if (!eligible(dst, stride, rows, op.w, op.h) || (stride * 2) % lineSize ||
        x + op.w > stride || y + op.h > rows || !(videoCaps() & op.op)) return false;
    if (op.op != CELER_VIDEO_FILL && (!esp_ptr_external_ram(src) ||
        uintptr_t(src) % lineSize || (op.srcStride * 2) % lineSize)) return false;
    // O driver invalida uma janela de linhas completas antes do DMA.
    // Esvaziar a cache primeiro preserva pixels vizinhos escritos pela CPU.
    if (op.w != stride && esp_cache_msync(dst + y * stride, op.h * stride * 2,
                                          ESP_CACHE_MSYNC_FLAG_DIR_C2M) != ESP_OK) return false;
    if (op.op == CELER_VIDEO_FILL)
        return fillPpa(dst, stride, rows, x, y, op.w, op.h, op.color);
    if (op.op == CELER_VIDEO_SCALE2) {
        if (op.w != 2 * op.srcW || op.h != 2 * op.srcH || (x | op.w) % 2) return false;
        ppa_srm_oper_config_t scale = {};
        scale.in.buffer = src;
        scale.in.pic_w = op.srcStride;
        scale.in.block_w = op.srcW;
        scale.in.pic_h = scale.in.block_h = op.srcH;
        scale.out.buffer = dst;
        scale.out.buffer_size = stride * rows * 2;
        scale.out.pic_w = stride;
        scale.out.pic_h = rows;
        scale.out.block_offset_x = x;
        scale.out.block_offset_y = y;
        scale.in.srm_cm = scale.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
        scale.scale_x = scale.scale_y = 2.0f;
        scale.rotation_angle = PPA_SRM_ROTATION_ANGLE_0;
        scale.mode = PPA_TRANS_MODE_BLOCKING;
        // Interpolar canais RGB reais. O SRM so troca bytes na entrada.
        scale.byte_swap = true;
        if (ppa_do_scale_rotate_mirror(scaleEngine, &scale) != ESP_OK) return false;
        using Pair = uint32_t __attribute__((may_alias));
        for (unsigned j = y; j < y + op.h; ++j) {
            auto* row = reinterpret_cast<Pair*>(dst + j * stride + x);
            for (unsigned i = 0; i < op.w/2; ++i) {
                const uint32_t v = __builtin_bswap32(row[i]);
                row[i] = (v >> 16) | (v << 16);
            }
        }
        return esp_cache_msync(dst + y * stride, op.h * stride * 2,
                               ESP_CACHE_MSYNC_FLAG_DIR_C2M) == ESP_OK;
    }
    if (op.op != CELER_VIDEO_COPY) return false;
    async_color_convert_request_t copy = {};
    copy.src_buffer = src;
    copy.src_stride = op.srcStride;
    copy.src_height = op.srcH;
    copy.dst_buffer = dst;
    copy.dst_stride = stride;
    copy.dst_height = rows;
    copy.dst_x = x;
    copy.dst_y = y;
    copy.copy_width = op.w;
    copy.copy_height = op.h;
    copy.src_color_format = copy.dst_color_format = ESP_COLOR_FOURCC_RGB16;
    return esp_color_convert_blocking(copyEngine, &copy, -1) == ESP_OK;
}

bool BoardDisplay::fill565(void* dst, unsigned stride, unsigned rows, unsigned x, unsigned y,
                           unsigned w, unsigned h, uint32_t raw) {
    if (w < 32 || !h) return false;
    if (fillPpa(dst, stride, rows, x, y, w, h, raw)) return true;
    // XespV: oito pixels por escrita no buffer de composicao. No painel
    // direto, deixar a CPU do LGFX rastrear a regiao para writeback.
    if ((x | stride | w) % 8 || reinterpret_cast<uintptr_t>(dst) % 16) return false;
    alignas(16) const uint16_t color = raw;
    guition_fill_rows(static_cast<uint16_t*>(dst) + stride * y + x, &color,
                      w / 8, h, (stride - w) * 2);
    return true;
}

bool BoardDisplay::blit565(void* dst, unsigned stride, unsigned rows, unsigned x, unsigned y,
                           unsigned w, unsigned h, const lgfx::pixelcopy_t* src) {
    if (!copyEngine || !eligible(dst, stride, rows, w, h) || !src->no_convert ||
        src->transp != lgfx::pixelcopy_t::NON_TRANSP || src->src_bits != 16 ||
        src->src_x < 0 || src->src_y < 0 || src->src_bitwidth > 16383 ||
        src->src_x + w > src->src_bitwidth || src->src_y + h > 16383 ||
        !esp_ptr_external_ram(src->src_data)) return false;

    // A copia DMA nao pode sobrepor a origem. O recorte ja vem do LGFX.
    const uintptr_t from = reinterpret_cast<uintptr_t>(src->src_data);
    const uintptr_t to = reinterpret_cast<uintptr_t>(dst);
    if (from < to + 2 * stride * rows && to < from + 2 * src->src_bitwidth * (src->src_y + h))
        return false;
    async_color_convert_request_t op = {};
    op.src_buffer = src->src_data;
    op.src_stride = src->src_bitwidth;
    op.src_height = src->src_y + h;
    op.src_x = src->src_x;
    op.src_y = src->src_y;
    op.dst_buffer = dst;
    op.dst_stride = stride;
    op.dst_height = rows;
    op.dst_x = x;
    op.dst_y = y;
    op.copy_width = w;
    op.copy_height = h;
    op.src_color_format = op.dst_color_format = ESP_COLOR_FOURCC_RGB16;
    return esp_color_convert_blocking(copyEngine, &op, -1) == ESP_OK;
}

void BoardDisplay::preserveRows(void* dst, const void* src, unsigned rows) {
    // Cabecalho e rodape do launcher durante o arrasto. Os dois buffers
    // sao disjuntos, em PSRAM e alinhados pela alocacao do esp_lcd.
    if (copyEngine && rows >= minPixels / 1024) {
        async_color_convert_request_t op = {};
        op.src_buffer = src;
        op.dst_buffer = dst;
        op.src_stride = op.dst_stride = op.copy_width = 1024;
        op.src_height = op.dst_height = op.copy_height = rows;
        op.src_color_format = op.dst_color_format = ESP_COLOR_FOURCC_RGB16;
        if (esp_color_convert_blocking(copyEngine, &op, -1) == ESP_OK) return;
    }
    memcpy(dst, src, rows * 2048);
}

void BoardDisplay::Panel::writeFillRectPreclipped(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w,
                                                  uint_fast16_t h, uint32_t raw) {
    if (_internal_rotation || !fillPpa(framebuffer(), 1024, 600, x, y, w, h, raw))
        Panel_FrameBufferBase::writeFillRectPreclipped(x, y, w, h, raw);
}

// Fotos nativas: RGB565 ja na ordem de bytes do painel. Blocos incompletos,
// imagens grandes e falta de PSRAM seguem pelo decoder em fluxo do LGFX.
bool BoardDisplay::drawJpeg(lgfx::LGFXBase* target, const char* path, int x, int y) {
    std::unique_ptr<FILE, int (*)(FILE*)> file(fopen(path, "rb"), fclose);
    if (!file || fseek(file.get(), 0, SEEK_END)) return false;
    const long len = ftell(file.get());
    if (len < 128 || len > 1024 * 1024 || fseek(file.get(), 0, SEEK_SET)) return false;
    using Buffer = std::unique_ptr<uint8_t, decltype(&free)>;
    jpeg_decode_memory_alloc_cfg_t mem = {};
    size_t bytes = 0;
    mem.buffer_direction = JPEG_DEC_ALLOC_INPUT_BUFFER;
    Buffer input(static_cast<uint8_t*>(jpeg_alloc_decoder_mem(len, &mem, &bytes)), free);
    if (!input || fread(input.get(), 1, len, file.get()) != size_t(len)) return false;
    file.reset();
    jpeg_decode_picture_info_t info = {};
    if (jpeg_decoder_get_info(input.get(), len, &info) != ESP_OK ||
        !info.width || !info.height || info.width > 2048 || info.height > 2048 ||
        (info.width | info.height) % 16 || info.width * info.height > 2 * 1024 * 1024 ||
        info.sample_method == JPEG_DOWN_SAMPLING_GRAY) return false;
    mem.buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER;
    const unsigned expected = 2 * info.width * info.height;
    Buffer output(static_cast<uint8_t*>(jpeg_alloc_decoder_mem(expected, &mem, &bytes)), free);
    if (!output) return false;
    jpeg_decode_engine_cfg_t engine = {};
    engine.timeout_ms = 250;
    jpeg_decoder_handle_t decoder = nullptr;
    if (jpeg_new_decoder_engine(&engine, &decoder) != ESP_OK) return false;
    jpeg_decode_cfg_t cfg = {};
    cfg.output_format = JPEG_DECODE_OUT_FORMAT_RGB565;
    cfg.rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_RGB;
    cfg.conv_std = JPEG_YUV_RGB_CONV_STD_BT601;
    uint32_t actual = 0;
    auto err = jpeg_decoder_process(decoder, &cfg, input.get(), len, output.get(), bytes, &actual);
    jpeg_del_decoder_engine(decoder);
    if (err != ESP_OK || actual != expected) return false;
    target->pushImage(x, y, info.width, info.height, reinterpret_cast<const lgfx::swap565_t*>(output.get()));
    return true;
}
