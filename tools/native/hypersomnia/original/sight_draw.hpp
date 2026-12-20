#pragma once
namespace rv_display {
static Sight previousSight;
static size_t sightBytes() {
    return __builtin_offsetof(Sight, edges) + state.sight.count * sizeof(SightEdge);
}
static bool sameSight() {
    return !__builtin_memcmp(&state.sight, &previousSight, sightBytes());
}
static int radarX[GridW], radarY[GridH];
static void lightPalette() {
    for (int x = 0; x < GridW; x++)
        radarX[x] = (2 * x + 1) * storage->data.level.width / (8 * GridW);
    for (int y = 0; y < GridH; y++)
        radarY[y] = (2 * y + 1) * storage->data.level.height / (8 * GridH);
    // Realce discreto do piso no setor visivel. Nao altera os sprites.
    for (int i = 0; i < 256; ++i) {
        const int c = storage->data.palette[i];
        floorColors[0][i] = c;
        floorColors[1][i] = (std::min(31, (c >> 11) + 1) << 11) | (std::min(63, ((c >> 5) & 63) + 3) << 5) |
                            std::min(31, (c & 31) + 2);
        for (int light = 0; light < 2; ++light)
            floorPairs[light][i] = pairPixels(floorColors[light][i]);
    }
}
static uint32_t changedLight[Bands];
static void visibility() {
    __builtin_memset(changedLight, 0, sizeof changedLight);
    auto &s = state.sight;
    maskX = layer.x;
    maskY = layer.y;
    if (sameSight())
        return;
    __builtin_memcpy(&previousSight, &s, sightBytes());
    auto &next = buffers[mask == buffers];
    next.build(s);
    // Se a camera nao mudou, basta invalidar os blocos em que mudou a luz.
    if (panelCache.last.x == layer.x && panelCache.last.y == layer.y) {
        for (int y = 0; y < H; y += TileH)
            for (int w = 0; w < SightMask::words; w++) {
                uint32_t diff = 0;
                for (int i = y; i < y + TileH; i++)
                    diff |= next.bits[i][w] ^ mask->bits[i][w];
                if (diff) {
                    unsigned dirty = (diff & 65535u ? 1u : 0u) | (diff >> 16 ? 2u : 0u);
                    changedLight[y / TileH] |= dirty << (2 * w);
                }
            }
    }
    mask = &next;
    for (int i = 0; i < Bands; i++)
        panelCache.last.tiles[i] |= changedLight[i];
}
} // namespace rv_display
