#pragma once
/** @file NativeVideo.h
 *  @brief Limites da superficie e da scratch, comuns ao loader e ao teste host.
 */
#include "../../tools/native/common/celer_screen.h"
#include <stddef.h>
#include <string.h>
#include "../Display/DirtyRects.h"

namespace NativeVideo {
/** Moldura de um alvo SWP1. As caixas inclusivas vem recortadas do
 *  FrameSprite. Cada nova escrita vai a duas apresentacoes consecutivas.
 *  Retorna true se a cena interna ainda contem o quadro de duas trocas atras. */
template<int K>
class Overlay {
    using Rect = celer::DirtyRect;
    Rect last{};
    celer::ClippedRect pending[K];
    int count = 0;
    bool initialized = false, ready = false;
public:
    void reset() { initialized = false; }

    bool compose(uint16_t* dst, int pitch, const uint16_t* src, int stride,
                 int width, int height, Rect view, const celer::ClippedRect* dirty, int n) {
        const bool changed = !initialized || last.l != view.l || last.r != view.r ||
                             last.t != view.t || last.b != view.b;
        const celer::ClippedRect all{0, 0, (uint16_t)(width-1), (uint16_t)(height-1)};
        if (changed) {
            last = view;
            initialized = true;
            ready = false;
            dirty = &all;
            n = 1;
            count = 0;
        }
        auto copy = [&](celer::ClippedRect box) {
            for (int y = box.t; y <= box.b; ++y) {
                auto span = [&](int left, int right) {
                    if (left <= right)
                        memcpy(dst + y*pitch + left, src + y*stride + left,
                               size_t(right-left+1) * sizeof(uint16_t));
                };
                if (y < view.t || y > view.b) span(box.l, box.r);
                else {
                    span(box.l, box.r < view.l ? box.r : view.l-1);
                    span(box.l > view.r ? box.l : view.r+1, box.r);
                }
            }
        };
        for (int i = 0; i < count; ++i) copy(pending[i]);
        for (int i = 0; i < n; ++i) {
            copy(dirty[i]);
            pending[i] = dirty[i];
        }
        count = n;
        const bool retained = ready;
        ready = !changed;
        return retained;
    }
};

inline bool rowsValid(uint32_t first, uint32_t count, uint32_t height) {
    return first <= height && count <= height - first;
}

inline bool valid(const CelerVideoOp& op, unsigned width, unsigned height, size_t bytes) {
    if (!op.w || !op.h || unsigned(op.x) + op.w > width || unsigned(op.y) + op.h > height)
        return false;
    if (op.op == CELER_VIDEO_FILL) return true;
    if (op.op != CELER_VIDEO_COPY && op.op != CELER_VIDEO_SCALE2) return false;
    const unsigned scale = op.op == CELER_VIDEO_SCALE2 ? 2u : 1u;
    if (scale * op.srcW != op.w || scale * op.srcH != op.h) return false;
    // Os descritores recebem a imagem inteira, inclusive o padding final.
    if (!op.srcW || !op.srcH || op.srcW > op.srcStride || op.srcStride > 16383 ||
        op.srcH > 16383 || (op.srcOffset & 1) || op.srcOffset > bytes) return false;
    return size_t(op.srcStride) * op.srcH <= (bytes - op.srcOffset) / 2;
}
} // namespace NativeVideo
