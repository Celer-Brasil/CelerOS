#pragma once
/** @file NativeVideo.h
 *  @brief Limites da superficie e da scratch, comuns ao loader e ao teste host.
 */
#include "../../tools/native/common/celer_screen.h"
#include <stddef.h>

namespace NativeVideo {
inline bool rowsValid(uint32_t first, uint32_t count, uint32_t height) {
    return first <= height && count <= height - first;
}

inline bool valid(const CelerVideoOp& op, unsigned width, unsigned height, size_t bytes) {
    if (!op.w || !op.h || unsigned(op.x) + op.w > width || unsigned(op.y) + op.h > height)
        return false;
    if (op.op == CELER_VIDEO_FILL) return true;
    if (op.op != CELER_VIDEO_COPY || op.srcW != op.w || op.srcH != op.h) return false;
    // Os descritores recebem a imagem inteira, inclusive o padding final.
    if (!op.srcW || !op.srcH || op.srcW > op.srcStride || op.srcStride > 16383 ||
        op.srcH > 16383 || (op.srcOffset & 1) || op.srcOffset > bytes) return false;
    return size_t(op.srcStride) * op.srcH <= (bytes - op.srcOffset) / 2;
}
} // namespace NativeVideo
