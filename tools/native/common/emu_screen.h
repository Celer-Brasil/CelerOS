#pragma once
// Composicao direta no vidro (FRAME_SCREEN, API 60) para os cores de
// emulador: escala nearest + carimbos do overlay, linha a linha, escritos UMA
// vez no alvo (framebuffer do painel por GDMA, ou o quadro do app).
//
// Mesmo algoritmo do Anemoia (tools/native/nes/NESBlob.cpp), generalizado:
//  - o alvo pode ser a TELA INTEIRA e o quadro escalado fica centrado nele:
//    as faixas de letterbox saem pretas daqui, e os carimbos (d-pad, botoes)
//    podem ficar fora do retangulo do jogo;
//  - o core entrega linhas de origem (row) enquanto emula; end() fecha as
//    linhas do alvo fora do quadro (faixas).
// Linha do alvo que nao mudou (hash da linha de origem + assinatura dos
// carimbos que a cobrem) nao e reescrita: o cenario parado do Atari custa
// quase nada.
//
// O caminho antigo (FRAME + SET_SCALE + nativeDraw) passava o quadro tres
// vezes pela PSRAM (escala, nativeDraw, present) mais o overlay em JS: bancada
// 4848, Pitfall: ~63 ms por quadro renderizado so de video.

#include "emu_compat.h"
#include "celer_screen.h"

#ifndef CLRN_FAST
#define CLRN_FAST
#endif

namespace emu {

using NativeScreen = CelerScreen;

class ScreenComposer
{
public:
#if defined(__riscv) || defined(CELER_HOST_TEST)
    static constexpr int kMaxW = 1024;
    static constexpr int kMaxH = 600;
#else
    static constexpr int kMaxW = 512;
    static constexpr int kMaxH = 512;
#endif
    static constexpr int kMaxSrcW = 320;
    static constexpr int kMaxSrcH = 256;
    static constexpr int kMaxStamps = 32;
    static constexpr int kMaxSlots = 12;  // 8 classicos + X/Y/L/R do SNES

    // lineBase/lineMix: 2 x kMaxW pixels; col: kMaxSrcW + 1 entradas. O blob
    // passa buffers da regiao fast (RAM interna): sao o caminho quente.
    void init(uint8_t* scratch, uint32_t grabOff, uint32_t grabCap, uint32_t stampOff,
              uint32_t stampCap, uint16_t* lineBase, uint16_t* lineMix, uint16_t* col)
    {
        scratch_ = scratch;
        grabOff_ = grabOff;
        grabCap_ = grabCap;
        stampOff_ = stampOff;
        stampCap_ = stampCap;
        lineBase_ = lineBase;
        lineMix_ = lineMix;
        col_ = col;
        srcW_ = srcH_ = scaleW_ = scaleH_ = 0;
        tgtW_ = tgtH_ = -1;
        lastTarget_ = -1;
        force_ = true;
        scr_ = nullptr;
        stampReset();
    }

    // Quadro de origem srcW x srcH escalado para scaleW x scaleH no centro
    // do alvo (o mesmo SET_SCALE do caminho antigo).
    bool setScale(int srcW, int srcH, int scaleW, int scaleH)
    {
        if (srcW <= 0 || srcW > kMaxSrcW || srcH <= 0 || srcH > kMaxSrcH) return false;
        if (scaleW <= 0 || scaleW > kMaxW || scaleH <= 0 || scaleH > kMaxH) return false;
        srcW_ = srcW;
        srcH_ = srcH;
        scaleW_ = scaleW;
        scaleH_ = scaleH;
        tgtW_ = tgtH_ = -1;  // geometria do alvo refeita no proximo begin
        return true;
    }

    // Inicio do quadro renderizado. false = alvo/geometria invalidos (o core
    // devolve "sem alvo" e o app cai no caminho antigo).
    bool begin(const NativeScreen* scr)
    {
        if (scr == nullptr || scr->px == nullptr || scaleW_ <= 0) return false;
        if (scr->w <= 0 || scr->w > kMaxW || scr->h <= 0 || scr->h > kMaxH) return false;
        if (scr->w < scaleW_ || scr->h < scaleH_) return false;
        geometry(scr->w, scr->h);
        // alvo trocou (painel <-> quadro do app) ou o vidro foi pintado por
        // fora desde o ultimo quadro (flags bit1, do firmware): tudo de novo
        if ((scr->flags & 2) || (scr->flags & 1) != lastTarget_) force_ = true;
        lastTarget_ = scr->flags & 1;
        // As linhas do jogo so escrevem o centro. Zera as laterais uma
        // vez por quadro, inclusive depois de uma troca de geometria.
        if (scaleW_ < tgtW_) {
            memset(lineBase_, 0, gx_ * 2);
            memset(lineBase_ + gx_ + scaleW_, 0, (tgtW_ - gx_ - scaleW_) * 2);
        }
        firstRow_ = tgtH_;
        endRow_ = 0;
        scr_ = scr;
        return true;
    }

    // Linha de origem sy (srcW pixels, RGB565 swap) -> linhas do alvo.
    void row(int sy, const uint16_t* src, uint16_t* previousFrame = nullptr)
    {
        if (scr_ == nullptr || sy < 0 || sy >= srcH_) return;
        int left = 0, right = srcW_;
        if (previousFrame) {
            // Reusa o FB ocioso no caminho direto. No Atari, mover um
            // sprite de 8 px pode mudar o hash de todas as 192 linhas.
            uint16_t* prev = previousFrame + sy * srcW_;
            if (!force_) {
                while (left < right && prev[left] == src[left]) ++left;
                while (right > left && prev[right - 1] == src[right - 1]) --right;
            }
            if (right > left) {
                left &= ~1;
                memcpy(prev + left, src + left, (size_t)(right - left) * 2);
            }
        } else {
            const uint32_t hsh = rowHash(src);
            if (!force_ && hsh == rowHash_[sy]) right = 0;
            rowHash_[sy] = hsh;
        }
        composeRow(sy, left, right, [&] { buildScaled(src); });
    }

    // Linhas de 256 pixels, alinhadas a 4 bytes. O core fornece oito
    // hashes persistentes por linha. Em vez de guardar o quadro anterior
    // inteiro, localiza os extremos alterados em blocos de 32 pixels.
    void row256(int sy, const uint16_t* src, uint32_t* hashes)
    {
        if (!scr_ || srcW_ != 256 || sy < 0 || sy >= srcH_) return;
        using Word [[gnu::may_alias]] = uint32_t;
        const Word* p = (const Word*)src;
        uint32_t* prev = hashes + sy * 8;
        int left = 0, right = 0;
        for (int i = 0; i < 8; i += 2, p += 32) {
            // Rotacao antes de multiplicar: no FNV com palavras inteiras,
            // dois pixels iguais na metade alta podiam cancelar a mudanca.
            // O S31 intercala duas cadeias independentes de rotacao e produto.
            uint32_t a = 2166136261u, b = a;
            for (int j = 0; j < 16; j++) {
                a += p[j];
                b += p[j + 16];
                a = ((a << 13) | (a >> 19)) * 0x9e3779b1u;
                b = ((b << 13) | (b >> 19)) * 0x9e3779b1u;
            }
            if (prev[i] != a) {
                if (!right) left = i * 32;
                right = i * 32 + 32;
                prev[i] = a;
            }
            if (prev[i + 1] != b) {
                if (!right) left = i * 32 + 32;
                right = i * 32 + 64;
                prev[i + 1] = b;
            }
        }
        if (force_) { left = 0; right = 256; }
        composeRow(sy, left, right, [&] {
            // emit pode ampliar o intervalo para a linha toda ou incluir
            // o pixel anterior ao alinhar o destino par.
            if (stampsChanged_ || scr_->put) buildScaled(src);
            else buildScaled(src, left && (col_[left] & 1) ? left - 1 : left, right);
        });
    }

    // Lotes NES: ambas as linhas tem 256 indices alinhados. Localiza o
    // intervalo alterado sem depender de hash. A enfase troca a paleta.
    void rowIndexed256(int sy, const uint8_t* src, const uint16_t* pal,
                       int emphasis, uint8_t* history)
    {
        if (!scr_ || srcW_ != 256 || sy < 0 || sy >= srcH_) return;
        using Word [[gnu::may_alias]] = uint32_t;
        Word* prev = (Word*)(history + 256 * sy);
        const Word* cur = (const Word*)src;
        int left = 0, right = 64;
        if (!force_ && rowHash_[sy] == (uint32_t)emphasis) {
            while (left < right && prev[left] == cur[left]) ++left;
            while (right > left && prev[right - 1] == cur[right - 1]) --right;
        }
        rowHash_[sy] = (uint32_t)emphasis;
        if (left < right) memcpy(prev + left, cur + left, 4 * (right - left));
        composeRow(sy, 4 * left, 4 * right, [&] { buildIndexed(src, pal); });
    }

    // NES: indices de 6 bits, paleta determinada pela enfase da linha.
    // Testa a mudanca ANTES da conversao e do aumento. O scroll fino
    // pode deixar a origem desalinhada para loads de 32 bits no Xtensa.
    void rowIndexed(int sy, const uint8_t* src, const uint16_t* pal, int emphasis)
    {
        if (scr_ == nullptr || sy < 0 || sy >= srcH_) return;
        using Word [[gnu::may_alias]] = uint32_t;
        uint32_t hash = (2166136261u ^ (uint32_t)emphasis) * 16777619u;
        const uint8_t* p = src;
        const uint8_t* end = src + srcW_;
        while (p < end && ((uintptr_t)p & 3u)) hash = (hash ^ *p++) * 16777619u;
        while (end - p >= 4) {
            hash = (hash ^ *(const Word*)p) * 16777619u;
            p += 4;
        }
        while (p < end) hash = (hash ^ *p++) * 16777619u;
        const bool same = !force_ && rowHash_[sy] == hash;
        rowHash_[sy] = hash;
        composeRow(sy, 0, same ? 0 : srcW_, [&] { buildIndexed(src, pal); });
    }

    // Fim do quadro: faixas fora do quadro escalado (preto + carimbos).
    void end()
    {
        if (scr_ == nullptr) return;
        for (int y = 0; y < tgtH_; y++) {
            if (y >= gy_ && y < gy_ + scaleH_) {
                y = gy_ + scaleH_ - 1;
                continue;
            }
            const uint32_t sig = stampSig(y);
            if (!force_ && sig == rowSig_[y]) continue;
            memset(lineBase_, 0, (size_t)tgtW_ * 2);
            emit(y, sig, lineBase_, 0, tgtW_);
        }
        celer_video_rows(scr_, endRow_ ? firstRow_ : 0, endRow_ ? endRow_ - firstRow_ : 0);
        stampsChanged_ = false;
        force_ = false;
        scr_ = nullptr;
    }

    // Quadro renderizado pelo caminho antigo: o vidro foi pintado por fora.
    void invalidate() { force_ = true; }

    // ---- carimbos -----------------------------------------------------
    uint32_t grabOff(int which) const { return grabOff_ + (which ? grabCap_ : 0); }
    // Troca as duas linhas de trabalho (lineBase/lineMix, kMaxW pixels cada)
    // por buffers do core (ex.: outra memoria durante o quadro).
    void setLineBuffers(uint16_t* lineBase, uint16_t* lineMix)
    {
        lineBase_ = lineBase;
        lineMix_ = lineMix;
    }

    // bytes da area de carimbos ja usados (dimensionar o layout do core)
    uint32_t stampUsed() const { return stampTop_; }

    // Carimbo de dois grabs (swap565): alpha pela diferenca de verde entre
    // o fundo branco e o preto; a cor sobre preto JA e a pre-multiplicada.
    bool stampMake(int id, int w, int h)
    {
        if (id < 0 || id >= kMaxStamps || w <= 0 || h <= 0) return false;
        if ((uint32_t)w * h * 2 > grabCap_) return false;
        const uint16_t* gb = (const uint16_t*)(scratch_ + grabOff_);
        const uint16_t* gw = (const uint16_t*)(scratch_ + grabOff_ + grabCap_);
        const uint32_t base = stampOff_ + stampTop_;
        const uint32_t idxBytes = 4u * (h + 1u);
        if (stampTop_ + idxBytes > stampCap_) return false;
        uint32_t* idx = (uint32_t*)(scratch_ + base);
        Run* runs = (Run*)(scratch_ + base + idxBytes);
        const uint32_t maxRuns = (stampCap_ - stampTop_ - idxBytes) / sizeof(Run);
        uint32_t nr = 0;
        for (int y = 0; y < h; y++) {
            idx[y] = nr;
            for (int x = 0; x < w; x++) {
                const uint32_t b = __builtin_bswap16(gb[y * w + x]);
                const uint32_t wv = __builtin_bswap16(gw[y * w + x]);
                int diff = (int)((wv >> 5) & 63) - (int)((b >> 5) & 63);
                if (diff < 0) diff = 0;
                const int a5 = ((63 - diff) * 32 + 31) / 63;  // 0..32
                if (a5 <= 0) continue;  // transparente: fora dos runs
                const uint32_t v = spread565(b) | ((uint32_t)(32 - (a5 > 32 ? 32 : a5)) << 27);
                if (nr > idx[y] && runs[nr - 1].v == v &&
                    runs[nr - 1].x + runs[nr - 1].len == x) {
                    runs[nr - 1].len++;
                    continue;
                }
                if (nr >= maxRuns) return false;
                runs[nr].x = (uint16_t)x;
                runs[nr].len = 1;
                runs[nr].v = v;
                nr++;
            }
        }
        idx[h] = nr;
        Stamp& st = stamps_[id];
        if (st.w) force_ = true;
        st.off = base;
        st.w = (uint16_t)w;
        st.h = (uint16_t)h;
        stampTop_ += (idxBytes + nr * (uint32_t)sizeof(Run) + 7u) & ~7u;
        return true;
    }

    // arg = slot | id << 4 | (x+256) << 10 | (y+256) << 20 (x/y no alvo);
    // bit 30 leva o bit 10 de x+256 em telas largas. id invalido limpa.
    bool stampPlace(int32_t arg)
    {
        const int slot = arg & 15, id = (arg >> 4) & 63;
        if (slot >= kMaxSlots) return false;
        if (id >= kMaxStamps || stamps_[id].w == 0) {
            if (slots_[slot].id >= 0) stampsChanged_ = true;
            slots_[slot].id = -1;
            return true;
        }
        const int x = ((arg >> 10) & 1023) | ((arg >> 20) & 1024);
        const int y = (arg >> 20) & 1023;
        Slot& sl = slots_[slot];
        if (sl.id != id || sl.x != x - 256 || sl.y != y - 256) stampsChanged_ = true;
        sl.id = (int8_t)id;
        sl.x = (int16_t)(x - 256);
        sl.y = (int16_t)(y - 256);
        return true;
    }

    void stampReset()
    {
        for (int k = 0; k < kMaxSlots; k++) slots_[k].id = -1;
        for (int i = 0; i < kMaxStamps; i++) stamps_[i].w = stamps_[i].h = 0;
        force_ = true;
        stampTop_ = 0;
    }

private:
    struct Stamp {
        uint32_t off;  // na scratch: indice u32[h+1] (1o run de cada linha) + runs
        uint16_t w, h;
    };
    // Carimbo em RUNS de pixels iguais: os controles sao preenchimentos
    // lisos, aneis e texto — poucos runs por linha.
    struct Run {
        uint16_t x, len;
        uint32_t v;  // cor pre-multiplicada espalhada | ia << 27 (0 = opaco)
    };
    struct Slot {
        int8_t id;  // -1 = vazio
        int16_t x, y;
    };

    static uint32_t spread565(uint32_t c) { return (c | (c << 16)) & 0x07E0F81Fu; }

    // run sobre a linha em bytes TROCADOS: out = pm + d * ia / 32
    static void blendRun(uint16_t* line, uint32_t v, int n)
    {
        const uint32_t ia = v >> 27;
        const uint32_t pm = v & 0x07E0F81Fu;
        if (ia == 0) {
            const uint16_t c = (uint16_t)__builtin_bswap16((uint16_t)(pm | (pm >> 16)));
            for (int i = 0; i < n; i++) line[i] = c;
            return;
        }
        for (int i = 0; i < n; i++) {
            const uint32_t d = __builtin_bswap16(line[i]);
            uint32_t r = pm + (((spread565(d) * ia) >> 5) & 0x07E0F81Fu);
            r &= 0x07E0F81Fu;
            line[i] = (uint16_t)__builtin_bswap16((uint16_t)(r | (r >> 16)));
        }
    }

    void geometry(int w, int h)
    {
        if (w == tgtW_ && h == tgtH_) return;
        tgtW_ = w;
        tgtH_ = h;
        gx_ = (w - scaleW_) / 2;
        gy_ = (h - scaleH_) / 2;
        // limite de coluna por pixel de origem: a divisao fica FORA do laco
        for (int sx = 0; sx <= srcW_; sx++)
            col_[sx] = (uint16_t)(gx_ + ((uint32_t)sx * scaleW_) / srcW_);
        // linha do quadro y mostra a linha de origem y*srcH/scaleH: a faixa
        // de sy comeca no menor y com y*srcH/scaleH >= sy
        for (int sy = 0; sy <= srcH_; sy++)
            y0_[sy] = (uint16_t)(((uint32_t)sy * scaleH_ + srcH_ - 1) / srcH_);
        force_ = true;
    }

    uint32_t rowHash(const uint16_t* src) const
    {
        const uint32_t* p = (const uint32_t*)src;
        uint32_t h = 2166136261u;
        for (int i = 0; i < srcW_ / 2; i++) h = (h ^ p[i]) * 16777619u;
        return h;
    }

    // assinatura dos carimbos que cobrem a linha y do alvo (0 = nenhum)
    uint32_t stampSig(int y) const
    {
        if (!force_ && !stampsChanged_) return rowSig_[y];
        uint32_t sig = 0;
        for (int k = 0; k < kMaxSlots; k++) {
            const Slot& sl = slots_[k];
            if (sl.id < 0 || y < sl.y || y >= sl.y + stamps_[sl.id].h) continue;
            sig = (sig ^ ((uint32_t)(k + 1) << 28) ^ ((uint32_t)sl.id << 22) ^
                   ((uint32_t)(sl.x + 256) << 11) ^ (uint32_t)(y - sl.y)) * 16777619u;
            sig |= 1u;  // linha com carimbo nunca tem assinatura 0
        }
        return sig;
    }

    template<class Build>
    void composeRow(int sy, int left, int right, Build build)
    {
        if (left == right && !stampsChanged_) return;
        bool built = false;
        for (int y = gy_ + y0_[sy], ye = gy_ + y0_[sy + 1]; y < ye; y++) {
            const uint32_t sig = stampSig(y);
            if (left == right && sig == rowSig_[y]) continue;
            if (!built) {
                build();
                built = true;
            }
            emit(y, sig, lineBase_, col_[left], col_[right]);
        }
    }

    // Mesmos limites floor(sx * largura / 256) de col_, por grupos
    // inteiros nas escalas comuns. Uma leitura de paleta por pixel NES.
    void buildIndexed(const uint8_t* src, const uint16_t* pal)
    {
        uint16_t* d = lineBase_ + gx_;
        if (scaleW_ == srcW_) {
            for (int i = 0; i < srcW_; i++) d[i] = pal[src[i] & 63];
        } else if (srcW_ == 256 && scaleW_ == 384) {
            for (int i = 0; i < 256; i += 2, d += 3) {
                d[0] = pal[src[i] & 63];
                d[1] = d[2] = pal[src[i + 1] & 63];
            }
        } else if (scaleW_ == srcW_ * 2) {
            for (int i = 0; i < srcW_; i++, d += 2)
                d[0] = d[1] = pal[src[i] & 63];
        } else if (srcW_ == 256 && scaleW_ == 480) {
            for (int i = 0; i < 256; i += 8, d += 15) {
                d[0] = pal[src[i] & 63];
                for (int j = 1; j < 8; j++)
                    d[2*j - 1] = d[2*j] = pal[src[i+j] & 63];
            }
        } else if (srcW_ == 256 && scaleW_ == 640) {
            for (int i = 0; i < 256; i += 2, d += 5) {
                d[0] = d[1] = pal[src[i] & 63];
                d[2] = d[3] = d[4] = pal[src[i+1] & 63];
            }
        } else if (scaleW_ == srcW_ * 4) {
            for (int i = 0; i < srcW_; i++, d += 4)
                d[0] = d[1] = d[2] = d[3] = pal[src[i] & 63];
        } else {
            int x = gx_;
            for (int i = 0; i < srcW_; i++) {
                const uint16_t px = pal[src[i] & 63];
                while (x < col_[i+1]) lineBase_[x++] = px;
            }
        }
    }

    void buildScaled(const uint16_t* src, int first = 0, int end = -1)
    {
        uint16_t* d = lineBase_;
        // begin() ja zerou as duas laterais. Na escala de 2 a 3x
        // cada pixel ocupa dois ou tres destinos consecutivos.
        if (scaleW_ >= 2 * srcW_ && scaleW_ <= 3 * srcW_) {
            if (end < 0) end = srcW_;
            for (int sx = first; sx < end; sx++) {
                const int x0 = col_[sx];
                const uint16_t px = src[sx];
                d[x0] = d[x0 + 1] = d[col_[sx + 1] - 1] = px;
            }
            return;
        }
        int x = gx_;
        for (int sx = 0; sx < srcW_; sx++) {
            const int next = col_[sx + 1];
            const uint16_t px = src[sx];
            while (x < next) d[x++] = px;
        }
    }

    // Na Guition o centro de 686 px comeca em x=169. O recorte de
    // emit() arredonda para 168, alinhado a 16 bytes como os dois buffers.
    static void copyPixels(uint16_t* dst, const uint16_t* src, int count)
    {
#if defined(EMU_VECTOR_COPY) && defined(__riscv_xespv)
        // PIE so existe no nucleo 1. Uma instrucao PIE no nucleo 0
        // migra a tarefa para o 1, serializando emulacao e desenho.
        unsigned core;
        asm volatile("csrr %0, mhartid" : "=r"(core));
        if (core == 1 && count >= 32 && !(((uintptr_t)dst | (uintptr_t)src) & 15)) {
            register uint16_t* d asm("a0") = dst;
            register const uint16_t* s asm("a1") = src;
            int n = count / 32;
            asm volatile(
                "1:\n"
                "esp.vld.128.ip q0, %1, 16\n"
                "esp.vld.128.ip q1, %1, 16\n"
                "esp.vld.128.ip q2, %1, 16\n"
                "esp.vld.128.ip q3, %1, 16\n"
                "esp.vst.128.ip q0, %0, 16\n"
                "esp.vst.128.ip q1, %0, 16\n"
                "esp.vst.128.ip q2, %0, 16\n"
                "esp.vst.128.ip q3, %0, 16\n"
                "addi %2, %2, -1\n"
                "bnez %2, 1b\n"
                : "+&r"(d), "+&r"(s), "+&r"(n) : : "memory");
            dst = d;
            src = s;
            count &= 31;
        }
#endif
        if (count) memcpy(dst, src, (size_t)count * 2);
    }

    // linha y pronta (base) + carimbos -> alvo
    void emit(int y, uint32_t sig, const uint16_t* base, int left, int right)
    {
        if (y < firstRow_) firstRow_ = y;
        if (y >= endRow_) endRow_ = y + 1;
        // GDMA recebe a linha inteira. Na copia parcial inclui as faixas
        // apenas ao trocar de alvo, mudar o carimbo ou invalidar o painel.
        const NativeScreen* scr = scr_;
        if (scr->put || force_ || rowSig_[y] != sig) { left = 0; right = tgtW_; }
        left &= ~1;
        rowSig_[y] = sig;
        const uint16_t* out = base;
        if (sig != 0) {
            copyPixels(lineMix_ + left, base + left, right - left);
            for (int k = 0; k < kMaxSlots; k++) {
                const Slot& sl = slots_[k];
                if (sl.id < 0) continue;
                const Stamp& st = stamps_[sl.id];
                const int ry = y - sl.y;
                if (ry < 0 || ry >= st.h || sl.x >= right || sl.x + st.w <= left) continue;
                const uint32_t* idx = (const uint32_t*)(scratch_ + st.off);
                const Run* runs = (const Run*)(scratch_ + st.off + 4u * (st.h + 1u));
                for (uint32_t r = idx[ry], re = idx[ry + 1]; r < re; r++) {
                    int x0 = sl.x + runs[r].x, x1 = x0 + runs[r].len;
                    if (x0 < left) x0 = left;
                    if (x1 > right) x1 = right;
                    if (x0 < x1) blendRun(lineMix_ + x0, runs[r].v, x1 - x0);
                }
            }
            out = lineMix_;
        }
        if (scr->put != nullptr) scr->put(scr->putCtx, y, out);
        else {
            copyPixels(scr->px + (size_t)y * scr->stride + left, out + left, right - left);
        }
    }

    uint8_t* scratch_ = nullptr;
    uint32_t grabOff_ = 0, grabCap_ = 0, stampOff_ = 0, stampCap_ = 0, stampTop_ = 0;
    uint16_t* lineBase_ = nullptr;
    uint16_t* lineMix_ = nullptr;
    uint16_t* col_ = nullptr;
    int srcW_ = 0, srcH_ = 0, scaleW_ = 0, scaleH_ = 0;
    // Inicializadores TODOS zero: o blob pode por o objeto na regiao fast
    // (.clrn_fast e NOBITS, zerada pelo loader). Os valores reais saem do
    // init(), chamado no INIT antes de qualquer uso.
    int tgtW_ = 0, tgtH_ = 0, gx_ = 0, gy_ = 0;
    int firstRow_ = 0, endRow_ = 0;
    int lastTarget_ = 0;
    bool force_ = false, stampsChanged_ = false;
    const NativeScreen* scr_ = nullptr;
    uint16_t y0_[kMaxSrcH + 1] = {0};
    uint32_t rowHash_[kMaxSrcH] = {0};
    uint32_t rowSig_[kMaxH] = {0};
    Stamp stamps_[kMaxStamps] = {};
    Slot slots_[kMaxSlots] = {};
};

}  // namespace emu
