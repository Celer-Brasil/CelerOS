#ifndef CELER_BOARDS_HEADLESS_DISPLAY_H
#define CELER_BOARDS_HEADLESS_DISPLAY_H

#include <stdint.h>
#include "sdkconfig.h"

#if !CONFIG_CELEROS_UI
// O kernel e o launcher compartilham uma referencia concreta mesmo sem
// vidro. Nao herdar de LGFX_Device: so a vtable do painel ja arrastava
// fontes, conversores de pixels e drivers para o firmware.
class BoardDisplay {
public:
    void init() {}
    void setBrightness(uint8_t) {}
    void clearClipRect() {}
};

#else
// Build de teste com UI ligada numa placa sem vidro: aceita os desenhos
// sem alocar framebuffer nem inicializar um barramento fisico.
#include "../Display/Display.h"

#include <lgfx/v1/misc/pixelcopy.hpp>  // pixelcopy_t (o Panel_FrameBufferBase so previa)
#include <lgfx/v1/panel/Panel_FrameBufferBase.hpp>

class BoardDisplay : public CelerDisplayBase {
public:
    BoardDisplay(void) {
        {
            auto cfg = _panel.config();
            cfg.memory_width = 240;   // mesmo espaco virtual das outras placas:
            cfg.memory_height = 320;  // UI::sx/sy = 1 e apps nao precisam saber
            cfg.panel_width = 240;
            cfg.panel_height = 320;
            cfg.bus_shared = false;
            _panel.config(cfg);
        }
        setPanel(&_panel);
    }

private:
    // Painel burro: tudo que escrever some; leitura devolve zeros (o /screen
    // e o screencap servem imagem vazia — sem framebuffer nao ha o que ler).
    class StubPanel : public lgfx::Panel_FrameBufferBase {
    public:
        void setWindow(uint_fast16_t xs, uint_fast16_t ys, uint_fast16_t xe, uint_fast16_t ye) override {
            (void)xs; (void)ys; (void)xe; (void)ye;
        }
        void drawPixelPreclipped(uint_fast16_t x, uint_fast16_t y, uint32_t rawcolor) override {
            (void)x; (void)y; (void)rawcolor;
        }
        void writeFillRectPreclipped(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, uint32_t rawcolor) override {
            (void)x; (void)y; (void)w; (void)h; (void)rawcolor;
        }
        void writeBlock(uint32_t rawcolor, uint32_t length) override {
            (void)rawcolor; (void)length;
        }
        void writeImage(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, lgfx::pixelcopy_t* param, bool use_dma) override {
            (void)x; (void)y; (void)w; (void)h; (void)param; (void)use_dma;
        }
        void writeImageARGB(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, lgfx::pixelcopy_t* param) override {
            (void)x; (void)y; (void)w; (void)h; (void)param;
        }
        void writePixels(lgfx::pixelcopy_t* param, uint32_t len, bool use_dma) override {
            (void)param; (void)len; (void)use_dma;
        }
        void display(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h) override {
            (void)x; (void)y; (void)w; (void)h;
        }
        void copyRect(uint_fast16_t dst_x, uint_fast16_t dst_y, uint_fast16_t w, uint_fast16_t h, uint_fast16_t src_x, uint_fast16_t src_y) override {
            (void)dst_x; (void)dst_y; (void)w; (void)h; (void)src_x; (void)src_y;
        }
        void readRect(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, void* dst, lgfx::pixelcopy_t* param) override {
            (void)x; (void)y;
            // screencap/screenshot leem RGB565; o tamanho do destino vem do
            // pixelcopy (bits por pixel) — zera em qualquer profundidade
            size_t rowBytes = ((size_t)w * param->dst_bits + 7) / 8;
            memset(dst, 0, rowBytes * h);
        }
    };

    StubPanel _panel;
};

#endif  // CONFIG_CELEROS_UI
#endif  // CELER_BOARDS_HEADLESS_DISPLAY_H
