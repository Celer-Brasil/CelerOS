// Compilador das poses de arma, miniaturas das arenas e sons do projeto.
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <vector>
#include <iostream>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb/stb_image.h"
#include "stb/stb_vorbis.c"
#include "lz4/lz4.h"
#include "bridge.hpp"
#include "gait.hpp"
using namespace std;
struct Tex {
    unsigned char *px;
    int w, h;
    Tex(const string &path) {
        px = stbi_load(path.c_str(), &w, &h, nullptr, 4);
        if (!px)
            throw runtime_error(path);
    }
    ~Tex() { stbi_image_free(px); }
    void over(float *out, int x, int y) const {
        if (x < 0 || x >= w || y < 0 || y >= h)
            return;
        const auto *p = px + (x + y * w) * 4;
        for (int k = 0; k < 4; k++)
            out[k] += (p[k] - out[k]) * p[3] / 255.f;
    }
};
static uint16_t rgb(const float *v, float light = 1.f) {
    auto c = [&](int i) { return clamp(int(v[i] * light), 0, 255); };
    return (c(0) >> 3) << 11 | (c(1) >> 2) << 5 | (c(2) >> 3);
}
static void write_pose(ifstream &f, ofstream &bank, ofstream &header) {
    uint16_t frames[8][Sh][Sw]{};
    string gun, head;
    float ax, ay;
    f >> gun >> head >> ax >> ay;
    Tex g(gun), h(head);
    for (auto &frame : frames) {
        string body;
        float gx, gy, hx, hy;
        f >> body >> gx >> gy >> hx >> hy;
        Tex b(body);
        for (int j = 0; j < Sh; j++)
            for (int i = 0; i < Sw; i++) {
                float sum[4] = {};
                for (int y = 0; y < 4; y++)
                    for (int x = 0; x < 4; x++) {
                        int u = (i - Sw / 2) * 4 + x, v = (j - Sh / 2) * 4 + y;
                        float p[4] = {};
                        b.over(p, u + b.w / 2, v + b.h / 2);
                        if (gun.find("/blank.png") == string::npos)
                            g.over(p, u - gx + g.w / 2 + ax, v - gy + g.h / 2 + ay);
                        h.over(p, u - hx + h.w / 2, v - hy + h.h / 2);
                        for (int k = 0; k < 4; k++)
                            sum[k] += p[k] / 16;
                    }
                if (sum[3] >= 55)
                    frame[j][i] = rgb(sum, 1.27f) | 1;
            }
    }
    char data[sizeof frames];
    int n = LZ4_compress_default((const char *)frames, data, sizeof frames, sizeof data);
    if (!n)
        throw runtime_error(gun);
    header << "{" << bank.tellp() << "," << n << "},\n";
    bank.write(data, n);
}
static void sound(ifstream &f, ofstream &bank, ofstream &header) {
    string path;
    f >> path;
    if (path == "-") {
        header << "{0,0},\n";
        return;
    }
    int channels, rate;
    short *pcm = nullptr;
    int count = stb_vorbis_decode_filename(path.c_str(), &channels, &rate, &pcm);
    if (count < 1 || channels < 1 || rate < 8000)
        throw runtime_error(path);
    // Os eventos longos usam os primeiros 1,4 s com uma saida suave.
    int n = min(21000, int(int64_t(count) * 14700 / rate));
    vector<int8_t> mono(n);
    for (int i = 0; i < n; i++) {
        int a = int(int64_t(i) * rate / 14700) * channels, b = int(int64_t(i + 1) * rate / 14700) * channels;
        float v = 0;
        for (int j = a; j < b; j++)
            v += pcm[j];
        v = v / max(1, b - a) * min(1.f, (n - i) / 320.f);
        mono[i] = int8_t(clamp(int(copysign(sqrt(abs(v) * .49f), v)), -127, 127));
    }
    free(pcm);
    header << "{" << bank.tellp() << "," << n << "},\n";
    bank.write((char *)mono.data(), n);
}
// Mantem corpo e armas separados para combinar quaisquer duas maos
// sem duplicar o atlas para cada par. Usa as ancoras de cada quadro.
template <class Draw>
static void layer(ofstream &header, int w, int h, Draw draw, uint16_t *pixels = nullptr) {
    if (!pixels)
        header << "{";
    for (int j = 0; j < h; j++) {
        if (!pixels)
            header << "{";
        for (int i = 0; i < w; i++) {
            float sum[4] = {};
            for (int v = 0; v < 4; v++)
                for (int u = 0; u < 4; u++) {
                    float p[4] = {};
                    draw(p, i * 4 + u, j * 4 + v);
                    for (int k = 0; k < 4; k++)
                        sum[k] += p[k] / 16;
                }
            uint16_t color = sum[3] >= 55 ? (rgb(sum, 1.27f) | 1) : 0;
            if (pixels)
                *pixels++ = color;
            else
                header << color << ",";
        }
        if (!pixels)
            header << "},";
    }
    if (!pixels)
        header << "},\n";
}
static void write_dual(ifstream &f, ofstream &header) {
    int offsets[10][4]{};
    header << "};\nstatic constexpr uint16_t bodies[10][36][56]={\n";
    for (int i = 0; i < 10; i++) {
        string body, head;
        float x, y;
        f >> body >> head >> x >> y;
        for (auto &k : offsets[i]) {
            float px;
            f >> px;
            k = lround(px / 4);
        }
        Tex b(body), h(head);
        layer(header, Sw, Sh, [&](float *p, int u, int v) {
            u -= Sw * 2;
            v -= Sh * 2;
            b.over(p, u + b.w / 2, v + b.h / 2);
            h.over(p, u + h.w / 2 - x, v + h.h / 2 - y);
        });
    }
    header << "};\nstatic constexpr int8_t hands[10][4]={";
    for (auto &o : offsets)
        header << "{" << o[0] << "," << o[1] << "," << o[2] << "," << o[3] << "},";
    header << "};\nstatic constexpr uint16_t heldItems[40][16][32]={\n";
    for (int i = 0; i < 40; i++) {
        string name;
        float x, y;
        f >> name >> x >> y;
        Tex t(name);
        layer(header, 32, 16,
              [&](float *p, int u, int v) { t.over(p, u - 44 + t.w / 2 + x, v - 32 + t.h / 2 + y); });
    }
}
// Quadros de ataque nos mesmos indices usados pelo solver.
static void write_swings(ifstream &f, ofstream &header) {
    header << "};\nstatic constexpr uint8_t swingData[]={\n";
    int anchors[30][4];
    unsigned offsets[31] = {};
    unsigned k = 0;
    uint16_t pixels[Sw * Sh];
    char packed[LZ4_COMPRESSBOUND(sizeof pixels)];
    for (auto &a : anchors) {
        string body, head;
        float hx, hy, x, y, angle;
        f >> body >> head >> hx >> hy >> x >> y >> angle;
        float rad = angle * 3.14159265f / 180;
        a[0] = lround(x / 4);
        a[1] = lround(y / 4);
        a[2] = lround(cos(rad) * 256);
        a[3] = lround(sin(rad) * 256);
        Tex b(body), h(head);
        layer(
            header, Sw, Sh,
            [&](float *p, int u, int v) {
                u -= Sw * 2;
                v -= Sh * 2;
                b.over(p, u + b.w / 2, v + b.h / 2);
                h.over(p, u + h.w / 2 - hx, v + h.h / 2 - hy);
            },
            pixels);
        int size = LZ4_compress_default((const char *)pixels, packed, sizeof pixels, sizeof packed);
        uint16_t check[Sw * Sh];
        if (!size || LZ4_decompress_safe(packed, (char *)check, size, sizeof check) != sizeof check ||
            !equal(begin(pixels), end(pixels), begin(check)))
            throw runtime_error(body);
        for (int j = 0; j < size; ++j)
            header << unsigned(uint8_t(packed[j])) << ",";
        offsets[k + 1] = offsets[k] + size;
        k++;
    }
    header << "};\nstatic constexpr uint32_t swingOffsets[]={";
    for (auto offset : offsets)
        header << offset << ",";
    cout << "Ataques LZ4 " << offsets[30] << " de " << 30 * sizeof pixels << " B" << endl;
    header << "};\nstatic constexpr int16_t grip[30][4]={";
    for (auto &a : anchors)
        header << "{" << a[0] << "," << a[1] << "," << a[2] << "," << a[3] << "},";
}
int main(int argc, char **argv) {
    if (argc != 4)
        return 1;
    ifstream f(argv[1]);
    ofstream bank(argv[2], ios::binary), header(argv[3]);
    f.exceptions(ios::failbit | ios::badbit);
    header << "static constexpr uint16_t previews[3][80][144]={\n";
    for (int i = 0; i < 3; i++) {
        string name;
        f >> name;
        Tex img(name);
        header << "{";
        for (int y = 0; y < 80; y++) {
            header << "{";
            for (int x = 0; x < 144; x++) {
                float v[4] = {};
                for (int j = 0; j < 4; j++)
                    for (int k = 0; k < 4; k++) {
                        float p[4] = {};
                        img.over(p, (x * 4 + k) * img.w / 576, (y * 4 + j) * img.h / 320);
                        for (int c = 0; c < 3; c++)
                            v[c] += p[c] / 16;
                    }
                header << rgb(v, 1.25f) << ",";
            }
            header << "},\n";
        }
        header << "},\n";
    }
    header << "};\nstatic constexpr uint16_t icons[52][18][48]={\n";
    for (int i = 0; i < 52; ++i) {
        string path;
        f >> path;
        Tex t(path);
        float scale = max(t.w / 48.f, t.h / 18.f);
        header << "{";
        for (int y = 0; y < 18; y++) {
            header << "{";
            for (int x = 0; x < 48; x++) {
                float sum[4] = {};
                for (int j = 0; j < 3; j++)
                    for (int k = 0; k < 3; k++) {
                        float p[4] = {};
                        t.over(p, floor((x - 24 + (k + .5f) / 3) * scale + t.w * .5f),
                               floor((y - 9 + (j + .5f) / 3) * scale + t.h * .5f));
                        for (int c = 0; c < 4; c++)
                            sum[c] += p[c] / 9;
                    }
                header << (sum[3] > 38 ? (rgb(sum, 1.6f) | 1) : 0) << ",";
            }
            header << "},";
        }
        header << "},\n";
    }
    write_dual(f, header);
    write_swings(f, header);
    header << "};\nstatic constexpr Slice poses[]={\n";
    for (int i = 0; i < 84; i++)
        write_pose(f, bank, header);
    header << "};\nstatic constexpr Slice sounds[]={\n";
    unsigned n;
    f >> n;
    for (unsigned i = 0; i < n; i++)
        sound(f, bank, header);
    header << "};\nstatic constexpr int BankSize=" << bank.tellp() << ";\n";
    // Oito poses compartilhadas entre as equipes, sem leituras por passo no SD.
    header << "static constexpr uint16_t feet[][gait::Height][gait::Width]={\n";
    for (int i = 0; i < 2 * (gait::Frames - 1); ++i) {
        string path;
        f >> path;
        Tex t(path);
        if (t.w > gait::Width * 4 || t.h > gait::Height * 4)
            throw runtime_error(path);
        layer(header, gait::Width, gait::Height, [&](float *p, int u, int v) {
            t.over(p, u - gait::Width * 2 + t.w / 2, v - gait::Height * 2 + t.h / 2);
        });
    }
    header << "};\n";
    // As duas variantes de dragao usam os mesmos quadros.
    vector<uint16_t> fish;
    header << "static constexpr struct FishClip { int offset,w,h,frames; } fishClips[]={\n";
    for (int i = 0; i < 5; ++i) {
        int count, w = 0, h = 0;
        if (!(f >> count) || count < 1)
            throw runtime_error("Animacao ausente");
        for (int j = 0; j < count; ++j) {
            string path;
            f >> path;
            Tex t(path);
            if (!j) {
                w = (t.w + 3) / 4;
                h = (t.h + 3) / 4;
                header << "{" << fish.size() << "," << w << "," << h << "," << count << "},\n";
            }
            if (w != (t.w + 3) / 4 || h != (t.h + 3) / 4)
                throw runtime_error(path);
            auto start = fish.size();
            fish.resize(start + w * h);
            layer(header, w, h, [&](float *p, int u, int v) { t.over(p, u, v); }, fish.data() + start);
        }
    }
    header << "};\nstatic constexpr uint16_t fishPixels[]={";
    for (auto pixel : fish)
        header << pixel << ",";
    header << "};\n";
    vector<unsigned> masks;
    header << "static constexpr struct ParticleClip {int base, count, stop;} particleClips[]={\n";
    vector<array<unsigned, 4>> frames;
    for (int clip = 0; clip < 7; ++clip) {
        int count, stop;
        if (!(f >> count >> stop) || count < 1)
            throw runtime_error("Sequencia ausente");
        header << "{" << frames.size() << "," << count << "," << stop << "},\n";
        for (int i = 0; i < count; ++i) {
            string path;
            unsigned ms;
            if (!(f >> path >> ms))
                throw runtime_error("Quadro ausente");
            Tex t(path);
            unsigned w = (t.w + 3) / 4, h = (t.h + 3) / 4;
            frames.push_back({unsigned(masks.size()), w, h, ms});
            for (unsigned y = 0; y < h; ++y)
                for (unsigned x = 0; x < w; ++x) {
                    unsigned a = 0;
                    for (int j = 0; j < 4; ++j)
                        for (int k = 0; k < 4; ++k) {
                            int u = x * 4 + k, v = y * 4 + j;
                            if (u < t.w && v < t.h)
                                a += t.px[4 * (u + v * t.w) + 3];
                        }
                    masks.push_back(min(255u, (a + 4) / 8));
                }
        }
    }
    header << "};\nstatic constexpr struct ParticleImage {int offset,w,h,ms;} particleImages[]={\n";
    for (auto &p : frames)
        header << "{" << p[0] << "," << p[1] << "," << p[2] << "," << p[3] << "},\n";
    header << "};\nstatic constexpr uint8_t particleAlpha[]={";
    for (auto a : masks)
        header << a << ",";
    header << "};\n";
    cout << n << " IDs de som, 84 poses animadas, banco " << bank.tellp() << " B, peixes " << fish.size() * 2
         << " B, particulas " << masks.size() << " B\n";
    return !(bank && header);
}
