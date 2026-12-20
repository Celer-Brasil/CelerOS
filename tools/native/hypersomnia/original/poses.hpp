#pragma once
// As sequencias do SD tem oito quadros. Guardamos so o trecho entre o primeiro
// e o ultimo pixel visivel de cada linha, incluindo os vazios no meio.
using Pose = uint16_t[Sh][Sw];
struct Sequence {
    int index;
    struct Row {
        uint8_t x, width;
    } rows[8][Sh];
    uint16_t start[8], pixels[3328];
    uint8_t radius[8];
    bool read(CelerIO &io, Slice s) {
        // equip so roda ao abrir a arena ou depois da barreira de desenho.
        // O painel do CelerOS guarda a imagem anterior. prepare recompoe
        // os blocos do canvas antes de cada uso no proximo quadro.
        constexpr int bytes = 8 * sizeof(Pose);
        static_assert(bytes <= sizeof canvas);
        char *unpacked = reinterpret_cast<char *>(&canvas);
        index = -1;
        if (s.size > sizeof pixels || io.read(io.ctx, s.offset, pixels, s.size) != int(s.size) ||
            LZ4_decompress_safe(reinterpret_cast<const char *>(pixels), unpacked, s.size, bytes) != bytes)
            return false;
        unsigned used = 0;
        for (int frame = 0; frame < 8; frame++) {
            start[frame] = used;
            int limit = 13; // Inclui a sombra e os pes.
            for (int y = 0; y < Sh; y++) {
                uint16_t line[Sw];
                __builtin_memcpy(line, unpacked + (frame * Sh + y) * sizeof line, sizeof line);
                int x = 0, end = Sw;
                while (x < end && !line[x])
                    ++x;
                while (end > x && !line[end - 1])
                    --end;
                unsigned width = end - x;
                if (used + width > sizeof pixels / sizeof *pixels)
                    return false;
                rows[frame][y] = {uint8_t(x), uint8_t(width)};
                if (width) {
                    // A caixa de cada linha inclui o canto externo dos pixels.
                    // Um pixel extra cobre o arredondamento do eixo Q8.
                    int dx = std::max(Sw / 2 - x, end - Sw / 2);
                    int dy = std::max(Sh / 2 - y, y + 1 - Sh / 2);
                    while (limit < 32 && (limit - 1) * (limit - 1) < dx * dx + dy * dy)
                        ++limit;
                    __builtin_memcpy(pixels + used, line + x, width * sizeof *pixels);
                }
                used += width;
            }
            radius[frame] = limit;
        }
        return true;
    }
    void render(Pose &dst, int frame) const {
        __builtin_memset(dst, 0, sizeof dst);
        auto src = pixels + start[frame];
        for (int y = 0; y < Sh; y++) {
            auto row = rows[frame][y];
            if (!row.width)
                continue;
            __builtin_memcpy(dst[y] + row.x, src, row.width * sizeof *src);
            src += row.width;
        }
    }
};
