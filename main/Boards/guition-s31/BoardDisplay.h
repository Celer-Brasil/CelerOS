#pragma once
#include "../../Display/Display.h"
#include "../../Display/Touch_GT911_IDF.h"
#include <lgfx/v1/panel/Panel_FrameBufferBase.hpp>
#include <esp_cache.h>

/** RGB565 em PSRAM compartilhada pelo esp_lcd e pelo renderizador. */
class BoardDisplay : public CelerDisplayBase {
    class Panel : public lgfx::Panel_FrameBufferBase {
        uint8_t* lines[600] = {};
    public:
        uint8_t* framebuffer() { return lines[0]; }
        bool init(bool reset) override;
        void swapBuffers();
#if CONFIG_CELEROS_NATIVE_JOBS
        void submit();
#endif
        void writeImage(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h,
                        lgfx::pixelcopy_t* src, bool dma) override;
        void writeFillRectPreclipped(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w,
                                     uint_fast16_t h, uint32_t raw) override;
        lgfx::color_depth_t setColorDepth(lgfx::color_depth_t) override {
            return _read_depth = _write_depth = lgfx::color_depth_t::rgb565_2Byte;
        }
    } panel;
    class Light : public lgfx::ILight {
    public:
        bool init(uint8_t value) override;
        void setBrightness(uint8_t value) override;
    } light;
    lgfx::Touch_GT911_IDF touch;
public:
    BoardDisplay();
    static constexpr bool splitKeyboard = true;
    static void initGraphics();
    /** Aceleradores para o retangulo de nativeScreen. */
    static unsigned videoCaps();
    static bool videoTransfer(uint16_t* dst, unsigned stride, unsigned rows, unsigned x,
                              unsigned y, const CelerVideoOp& op, const uint16_t* src);
    /** Copia linhas inteiras entre os dois buffers do painel. */
    static void preserveRows(void* dst, const void* src, unsigned rows);
    static bool fill565(void* dst, unsigned stride, unsigned rows, unsigned x, unsigned y,
                        unsigned w, unsigned h, uint32_t raw);
    static bool blit565(void* dst, unsigned stride, unsigned rows, unsigned x, unsigned y,
                        unsigned w, unsigned h, const lgfx::pixelcopy_t* src);
    static bool drawJpeg(lgfx::LGFXBase* target, const char* path, int x, int y);
    /** O painel le o mesmo RGB565 swap do compositor, sem copia no present. */
    uint16_t* directFb(int32_t* stride) {
        if (getRotation() != 0) return nullptr;
        if (stride) *stride = 1024;
        return reinterpret_cast<uint16_t*>(panel.framebuffer());
    }
    uint16_t* backFb();
    void presentBackFb() { panel.swapBuffers(); }
#if CONFIG_CELEROS_NATIVE_JOBS
#define CELER_PANEL_PIPELINE 1
    void submitBackFb();
    static void finishBackFb();
#endif
    void directFbFlush(int32_t y, int32_t h) {
        auto* fb = panel.framebuffer();
        if (!fb || y < 0 || y >= 600 || h <= 0 || h > 600 - y) return;
        esp_cache_msync(fb + y * 2048, h * 2048, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
    }
};
