// Compilador de assets do host. Formato do painel: RGB565 big endian.
#include <png.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <algorithm>
struct Pixel {
    uint8_t r, g, b, a;
};
struct Sheet {
    png_image im{};
    std::vector<Pixel> pixels;
    Sheet(const char *path) {
        im.version = PNG_IMAGE_VERSION;
        assert(png_image_begin_read_from_file(&im, path));
        im.format = PNG_FORMAT_RGBA;
        pixels.resize(im.width * im.height);
        assert(png_image_finish_read(&im, nullptr, pixels.data(), 0, nullptr));
    }
    Pixel sample(int x, int y, int w, int h, int left, int top, int sw, int sh) const {
        int r = 0, g = 0, b = 0, a = 0;
        for (int j = 0; j < 4; j++)
            for (int i = 0; i < 4; i++) {
                int u = left + (x * 8 + i * 2 + 1) * sw / (8 * w);
                int v = top + (y * 8 + j * 2 + 1) * sh / (8 * h);
                auto c = pixels.at(v * im.width + u);
                r += c.r * c.a;
                g += c.g * c.a;
                b += c.b * c.a;
                a += c.a;
            }
        if (!a)
            return {};
        return {uint8_t(r / a), uint8_t(g / a), uint8_t(b / a), uint8_t(a / 16)};
    }
};
int main() {
    FILE *data = fopen("atlas.raw", "w+b"), *meta = fopen("atlas.inc", "w");
    assert(data && meta);
    auto emit = [&](Pixel c) {
        unsigned rgb = (c.r >> 3) << 11 | (c.g >> 2) << 5 | (c.b >> 3);
        fputc(rgb >> 8, data);
        fputc(rgb & 255, data);
    };
    Sheet bg("../tools/native/freeheroes/art/vale.png"), units("../tools/native/freeheroes/art/tropas.png");
    assert(units.im.width == 1536 && units.im.height == 1024);
    // Bloco 4x4: extremos em RGB565 e indices interpolados de 2 bits.
    auto dist = [](Pixel a, Pixel b) {
        int r = a.r - b.r, g = a.g - b.g, blue = a.b - b.b;
        return r * r + g * g + blue * blue;
    };
    auto compress = [&](const Sheet &bg, int w, int h, int part) {
        for (int y = 0; y < h; y += 4)
            for (int x = 0; x < w; x += 4) {
                Pixel block[16], lo{}, hi{};
                int longest = -1;
                for (int i = 0; i < 16; i++) {
                    block[i] = bg.sample(x + i % 4, y + i / 4, w, h, 0, part == 2 ? bg.im.height / 2 : 0,
                                         bg.im.width, part ? bg.im.height / 2 : bg.im.height);
                    for (int j = 0; j <= i; j++) {
                        int d = dist(block[i], block[j]);
                        if (d > longest) {
                            longest = d;
                            lo = block[i];
                            hi = block[j];
                        }
                    }
                }
                emit(lo);
                emit(hi);
                for (int row = 0; row < 4; row++) {
                    int code = 0;
                    for (int j = 0; j < 4; j++) {
                        Pixel c = block[row * 4 + j];
                        int t =
                            longest
                                ? std::clamp((2 * longest + 3 * (dist(c, lo) - dist(c, hi)) / 2) / longest,
                                             0, 3)
                                : 0;
                        code |= t << (2 * j);
                    }
                    fputc(code, data);
                }
            }
    };
    fprintf(meta, "constexpr int sitesOffset=%ld;\n", ftell(data));
    Sheet sites("../tools/native/freeheroes/art/sites.png");
    for (int n = 0; n < 8; n++)
        for (int y = 0; y < 44; y++)
            for (int x = 0; x < 44; x++) {
                auto p = sites.sample(x, y, 44, 44, n % 4 * 443, n / 4 * 443, 443, 443);
                emit(p.a < 100 ? Pixel{} : p);
            }

    fprintf(meta, "constexpr int spritesOffset=%ld;\n", ftell(data));
    Sheet elites("../tools/native/freeheroes/art/elites.png");
    assert(elites.im.width == 1254 && elites.im.height == 1254);
    const int boxes[][4] = {{0, 0, 498, 494},    {508, 0, 514, 494},   {1024, 0, 512, 500},
                            {4, 530, 470, 490},  {475, 526, 490, 492}, {966, 506, 570, 518},
                            {0, 26, 398, 350},   {421, 25, 417, 353},  {817, 23, 437, 355},
                            {10, 432, 397, 340}, {370, 401, 420, 376}, {782, 410, 472, 360},
                            {0, 820, 367, 367},  {361, 794, 415, 392}, {769, 798, 485, 390}};
    auto tile = [&](int n, int x, int y, int size) {
        auto b = boxes[n];
        // Separa os contornos que atravessam os recortes retangulares.
        int u = b[0] + x * b[2] / size, v = b[1] + y * b[3] / size;
        if ((n == 7 && u > 817 && v > 231) || (n == 8 && u < 844 && v < 245) ||
            (n == 9 && u >= 370 && v < 600) ||
            (n == 10 && ((u < 405 && v > 600) || (u >= 782 && v > 588))) ||
            (n == 11 && u < 790 && v < 587) || (n == 12 && u > 356) || (n == 13 && u > 768 && v < 1050) ||
            (n == 14 && u < 780 && v > 1050))
            return Pixel{};
        return (n < 6 ? units : elites).sample(x, y, size, size, b[0], b[1], b[2], b[3]);
    };
    // Paleta RGBA por tropa. Amostragem pelo ponto mais distante no espaco
    // de cores pre-multiplicadas. Indice zero reservado para transparencia.
    for (int n = 0; n < 15; n++) {
        constexpr int area = 80 * 80;
        Pixel pixels[area], color[area];
        uint8_t indices[area] = {};
        int cost[area];
        for (int i = 0; i < area; i++) {
            Pixel c = pixels[i] = tile(n, i % 80, i / 80, 80);
            int a = c.a;
            color[i] = {uint8_t(c.r * a / 255), uint8_t(c.g * a / 255), uint8_t(c.b * a / 255), c.a};
            cost[i] = 1000000;
        }
        Pixel next{}, point{};
        for (int k = 0; k < 256; k++) {
            emit(next);
            fputc(next.a, data);
            int worst = -1, idx = 0;
            for (int i = 0; i < area; i++) {
                int da = int(point.a) - color[i].a;
                int e = dist(point, color[i]) + da * da;
                if (e < cost[i]) {
                    cost[i] = e;
                    indices[i] = k;
                }
                if (cost[i] > worst) {
                    worst = cost[i];
                    idx = i;
                }
            }
            point = color[idx];
            next = pixels[idx];
        }
        fwrite(indices, 1, area, data);
    }
    Pixel icon[64 * 64];
    for (int i = 0; i < 4096; i++)
        icon[i] = tile(0, i % 64, i / 64, 64);
    png_image out{};
    out.version = PNG_IMAGE_VERSION;
    out.width = out.height = 64;
    out.format = PNG_FORMAT_RGBA;
    assert(png_image_write_to_file(&out, "FreeHeroes/icon.png", 0, icon, 0, nullptr));
    FT_Library lib;
    assert(!FT_Init_FreeType(&lib));
    fprintf(meta, "struct Glyph {int offset; uint8_t w,h; int8_t left,top; uint8_t advance;};\nstatic "
                  "constexpr Glyph fonts[][224]={\n");
    for (int size : {17, 22, 30}) {
        FT_Face face;
        assert(!FT_New_Face(lib,
                            size == 30 ? "/usr/share/fonts/truetype/liberation/LiberationSerif-Bold.ttf"
                                       : "/usr/share/fonts/truetype/lato/Lato-Heavy.ttf",
                            0, &face));
        FT_Set_Pixel_Sizes(face, 0, size);
        fprintf(meta, "{\n");
        for (int c = 32; c < 256; c++) {
            if ((c >= 127 && c < 192) ||
                (c >= 192 && c != 193 && c != 201 && c != 205 && c != 211 && c != 218 && c != 195 &&
                 c != 199 && c != 224 && c != 225 && c != 226 && c != 227 && c != 231 && c != 233 &&
                 c != 234 && c != 237 && c != 243 && c != 244 && c != 245 && c != 250)) {
                fprintf(meta, "{},\n");
                continue;
            }
            assert(!FT_Load_Char(face, c, FT_LOAD_RENDER));
            auto g = face->glyph;
            auto b = g->bitmap;
            fprintf(meta, "{%ld,%u,%u,%d,%d,%ld},\n", ftell(data), b.width, b.rows, g->bitmap_left,
                    g->bitmap_top, g->advance.x >> 6);
            // Dois pixels por byte, com alinhamento por glifo.
            for (unsigned i = 0; i < b.rows * b.width; i += 2) {
                auto alpha = [&](unsigned j) {
                    return (b.buffer[j / b.width * b.pitch + j % b.width] + 8) / 17;
                };
                fputc(alpha(i) | ((i + 1 < b.rows * b.width ? alpha(i + 1) : 0) << 4), data);
            }
        }
        fprintf(meta, "},\n");
        FT_Done_Face(face);
    }
    FT_Done_FreeType(lib);
    fprintf(meta, "};\nconstexpr int atlasBytes=%ld;\n", ftell(data));
    rewind(data);
    fprintf(meta, "static const uint8_t atlas[]={\n");
    int byte, index = 0;
    while ((byte = fgetc(data)) != EOF) {
        fprintf(meta, "%d,", byte);
        if (++index % 48 == 0)
            fputc('\n', meta);
    }
    fprintf(meta, "};\n");
    assert(!fclose(data));
    // Cenas versionadas no cartao. O codigo so retem a tabela de integridade.
    Sheet lands("../tools/native/freeheroes/art/lands.png");
    fprintf(meta, "static constexpr uint32_t sceneHash[]={");
    auto scene = [&](const char *path, const Sheet &sheet, int height, int part = 0) {
        data = fopen(path, "w+b");
        assert(data);
        compress(sheet, 1024, height, part);
        assert(ftell(data) == height * 512);
        rewind(data);
        uint32_t hash = 2166136261u;
        int c;
        while ((c = fgetc(data)) != EOF)
            hash = (hash ^ c) * 16777619u;
        fprintf(meta, "%uu,", hash);
        assert(!ferror(data) && !fclose(data));
    };
    scene("scenes/v030/city.bin", Sheet("../tools/native/freeheroes/art/aurora.png"), 600);
    scene("scenes/v030/map.bin", Sheet("../tools/native/freeheroes/art/map.png"), 440);
    scene("scenes/v030/vale.bin", bg, 440);
    scene("scenes/v030/tide.bin", lands, 440, 1);
    scene("scenes/v030/ash.bin", lands, 440, 2);
    fprintf(meta, "};\n");
    assert(!fclose(meta));
}
