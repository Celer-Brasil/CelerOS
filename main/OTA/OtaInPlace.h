#pragma once
/**
 * @file OtaInPlace.h
 * @brief Atualiza o firmware por cima dele mesmo (placa de slot unico).
 *
 * C puro e sem alocacao: o MESMO codigo roda no bootloader (aplica), no
 * firmware (ensaia antes de reiniciar) e no teste do host (corta a energia em
 * cada operacao de flash).
 *
 * Particao de update, em setores de 4 KB:
 *   0      controle: IpControl + marcas de fase
 *   1, 2   diario da ida e da volta: uma palavra por passo
 *   3, 4   rascunho, alternado a cada passo GRAVADO: o do ultimo passo anotado
 *          fica intacto enquanto o seguinte prepara o seu
 *   5...   pacote: delta de ida e delta de volta (deflate cru, janela 4 KB)
 *
 * Delta inflado, um passo por setor do alvo, na ordem que o gerador escolheu:
 *   varint zigzag: setor - (setor anterior + 1)
 *   ate encher o setor: varint n, n bytes literais; se faltar,
 *     varint len, varint zigzag (salto da origem), pares (varint iguais,
 *     varint difs, difs bytes) somando len. Byte = base + dif.
 *
 * Queda de energia: o passo monta o setor na RAM, grava no rascunho, anota o
 * CRC no diario e so entao apaga o destino. Diario com CRC que bate = refaz o
 * destino pelo rascunho. CRC que nao bate = o destino ainda esta intacto e o
 * passo e recalculado. Para isso valer, um passo so pode ler setores que ainda
 * nao foram gravados (ou o proprio): `done` confere em toda leitura.
 *
 * Gerador: tools/ota_inplace.py. Teste: test/test_ota_inplace.py.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Quem inclui traz o tinfl antes (ROM no bootloader, LovyanGFX no firmware):
// IP_TINFL (tipo), ip_tinfl_init(r) e ip_tinfl(r, in, inLen, base, out, outLen).

#define IP_SECTOR 4096u
#define IP_MAX_STEPS 1024u  // 4 MB: uma palavra por passo enche o setor do diario
#define IP_BLOB_OFF (5u * IP_SECTOR)
#define IP_NONE 0xFFFFFFFFu

typedef struct {
    uint32_t off, len;  // do delta, relativo a IP_BLOB_OFF
    uint32_t baseLen, targetLen;
} IpDelta;

typedef struct {
    char magic[4];  // "CIP1"
    IpDelta fwd, rev;
    uint32_t crc;   // dos campos acima
} IpControl;

// Marcas de fase, gravadas (1 -> 0) depois do controle. != 0xFFFFFFFF = feita.
enum { IP_FWD_DONE, IP_TRIAL, IP_CONFIRMED, IP_REV_DONE, IP_PHASES };
#define IP_PHASE_OFF 256u

typedef struct {
    void* ctx;
    // off relativo ao app (area 0) ou a particao de update (area 1).
    // Qualquer alinhamento na leitura; gravacao sempre multipla de 4.
    bool (*read)(void* ctx, int area, uint32_t off, void* dst, uint32_t n);
    bool (*write)(void* ctx, int area, uint32_t off, const void* src, uint32_t n);
    bool (*erase)(void* ctx, int area, uint32_t off);  // um setor
    // Ensaio: recebe cada setor pronto, na ordem dos passos. NULL = aplica.
    bool (*emit)(void* ctx, const uint8_t* data, uint32_t n);
    void (*tick)(void* ctx);  // watchdog; pode ser NULL
    uint32_t appSize, updSize;
} IpIo;

typedef struct {
    IP_TINFL inf;
    uint8_t win[4096];
    uint8_t sec[IP_SECTOR];
    uint8_t in[512];
    uint8_t done[IP_MAX_STEPS / 8];
    const IpIo* io;
    uint32_t src, left;       // delta ainda na flash
    uint32_t inPos, inLen;
    uint32_t winPos, outPos, outLen;
    bool ended, bad;
} IpWork;

static uint32_t ip_crc(const void* data, uint32_t n) {
    const uint8_t* p = (const uint8_t*)data;
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c & 0x7FFFFFFFu;  // nunca IP_NONE
}

static uint8_t ip_byte(IpWork* w) {
    while (w->outPos == w->outLen) {
        if (w->bad || w->ended) {
            w->bad = true;
            return 0;
        }
        if (w->inPos == w->inLen && w->left) {
            uint32_t n = w->left < sizeof(w->in) ? w->left : (uint32_t)sizeof(w->in);
            if (!w->io->read(w->io->ctx, 1, w->src, w->in, n)) {
                w->bad = true;
                return 0;
            }
            w->src += n;
            w->left -= n;
            w->inPos = 0;
            w->inLen = n;
        }
        size_t in = w->inLen - w->inPos, out = sizeof(w->win) - w->winPos;
        const int st = ip_tinfl(&w->inf, w->in + w->inPos, &in, w->win, w->win + w->winPos, &out);
        w->inPos += (uint32_t)in;
        w->outPos = w->winPos;
        w->outLen = w->winPos + (uint32_t)out;
        w->winPos = w->outLen & (sizeof(w->win) - 1);
        w->ended = st == 0;
        if (st < 0 || (!in && !out && !w->ended)) w->bad = true;
    }
    return w->win[w->outPos++];
}

static uint32_t ip_num(IpWork* w) {
    uint32_t v = 0;
    for (int shift = 0; shift < 35; shift += 7) {
        const uint8_t b = ip_byte(w);
        if (shift == 28 && b > 0x0F) break;
        v |= (uint32_t)(b & 0x7F) << shift;
        if (!(b & 0x80)) return v;
    }
    w->bad = true;
    return 0;
}

static uint32_t ip_zigzag(uint32_t v) { return v >> 1 ^ (0u - (v & 1)); }

// Le da imagem antiga; recusa setor que um passo anterior ja gravou.
static bool ip_base(IpWork* w, uint32_t off, uint8_t* dst, uint32_t n, uint32_t baseLen, bool skip) {
    if (off > baseLen || n > baseLen - off) return false;
    for (uint32_t s = off / IP_SECTOR; s <= (off + n - 1) / IP_SECTOR; s++)
        if (w->done[s >> 3] >> (s & 7) & 1) return false;
    return skip || w->io->read(w->io->ctx, 0, off, dst, n);
}

static bool ip_same(const IpIo* io, int area, uint32_t off, const uint8_t* src, uint32_t n) {
    uint8_t b[128];
    for (uint32_t i = 0; i < n; i += sizeof(b)) {
        const uint32_t k = n - i < sizeof(b) ? n - i : (uint32_t)sizeof(b);
        if (!io->read(io->ctx, area, off + i, b, k) || memcmp(b, src + i, k) != 0) return false;
    }
    return true;
}

static bool ip_put(const IpIo* io, int area, uint32_t off, const uint8_t* src) {
    for (int t = 0; t < 3; t++)
        if (io->erase(io->ctx, area, off) && io->write(io->ctx, area, off, src, IP_SECTOR) &&
            ip_same(io, area, off, src, IP_SECTOR))
            return true;
    return false;
}

static bool ip_word(const IpIo* io, uint32_t off, uint32_t v) {
    uint32_t r = 0;
    return io->write(io->ctx, 1, off, &v, 4) && io->read(io->ctx, 1, off, &r, 4) && r == v;
}

/** Aplica (ou ensaia, com io->emit) um delta. Repetir apos queda continua. */
static bool ip_apply(IpWork* w, const IpIo* io, const IpDelta* d, uint32_t journal) {
    const uint32_t steps = d->targetLen / IP_SECTOR + (d->targetLen % IP_SECTOR != 0);
    const uint32_t room = io->updSize - IP_BLOB_OFF;
    if (io->updSize <= IP_BLOB_OFF || !steps || steps > IP_MAX_STEPS || d->targetLen > io->appSize ||
        d->baseLen > io->appSize || d->off > room || d->len > room - d->off)
        return false;
    memset(w, 0, sizeof(*w));
    ip_tinfl_init(&w->inf);
    w->io = io;
    w->src = IP_BLOB_OFF + d->off;
    w->left = d->len;

    // Ultimo passo anotado; tudo antes dele ja esta no lugar
    uint32_t last = IP_NONE, mark = IP_NONE, puts = 0;
    for (uint32_t i = 0; !io->emit && i < steps; i++) {
        uint32_t v;
        if (!io->read(io->ctx, 1, journal + i * 4, &v, 4)) return false;
        if (v != IP_NONE) last = i, mark = v, puts++;
    }

    if (puts) puts--;  // o ultimo anotado reusa o rascunho dele

    uint32_t sector = IP_NONE, from = 0;
    for (uint32_t i = 0; i < steps; i++) {
        if (io->tick) io->tick(io->ctx);
        sector += 1 + ip_zigzag(ip_num(w));
        if (w->bad || sector >= steps || w->done[sector >> 3] >> (sector & 7) & 1) return false;
        const uint32_t at = sector * IP_SECTOR, scratch = (3 + (puts & 1)) * IP_SECTOR;
        const uint32_t size = d->targetLen - at < IP_SECTOR ? d->targetLen - at : IP_SECTOR;
        bool skip = last != IP_NONE && i < last;
        if (i == last) {
            if (!io->read(io->ctx, 1, scratch, w->sec, IP_SECTOR)) return false;
            skip = ip_crc(w->sec, IP_SECTOR) == mark;
            if (skip && (!ip_word(io, journal + i * 4, mark) ||
                         (!ip_same(io, 0, at, w->sec, IP_SECTOR) && !ip_put(io, 0, at, w->sec))))
                return false;
            if (skip) puts++;
        }
        // Com skip o conteudo e so percorrido, para achar o proximo passo
        if (!skip) memset(w->sec, 0xFF, IP_SECTOR);
        for (uint32_t pos = 0; pos < size;) {
            uint32_t n = ip_num(w);
            if (w->bad || n > size - pos) return false;
            for (; n; n--, pos++) {
                const uint8_t b = ip_byte(w);
                if (!skip) w->sec[pos] = b;
            }
            if (pos == size) break;
            n = ip_num(w);
            from += ip_zigzag(ip_num(w));
            if (w->bad || !n || n > size - pos ||
                !ip_base(w, at + pos + from, w->sec + pos, n, d->baseLen, skip))
                return false;
            while (n) {
                const uint32_t same = ip_num(w);
                if (w->bad || same > n) return false;
                pos += same;
                n -= same;
                uint32_t lit = ip_num(w);
                if (w->bad || lit > n || (!same && !lit)) return false;
                n -= lit;
                for (; lit; lit--, pos++) {
                    const uint8_t b = ip_byte(w);
                    if (!skip) w->sec[pos] = (uint8_t)(w->sec[pos] + b);
                }
            }
        }
        if (w->bad) return false;
        if (io->emit) {
            if (!io->emit(io->ctx, w->sec, size)) return false;
        } else if (!skip && !ip_same(io, 0, at, w->sec, IP_SECTOR)) {
            if (!ip_put(io, 1, scratch, w->sec) ||
                !ip_word(io, journal + i * 4, ip_crc(w->sec, IP_SECTOR)) || !ip_put(io, 0, at, w->sec))
                return false;
            puts++;
        }
        w->done[sector >> 3] |= (uint8_t)(1u << (sector & 7));
    }
    // O deflate precisa acabar aqui, sem sobra
    while (!w->ended && !w->bad && w->outPos == w->outLen) {
        ip_byte(w);
        if (!w->bad) return false;
    }
    return w->ended && w->outPos == w->outLen;
}

static bool ip_phase(const IpIo* io, int phase) {
    uint32_t v = 0;
    return io->read(io->ctx, 1, IP_PHASE_OFF + phase * 4, &v, 4) && v != IP_NONE;
}

static bool ip_set(const IpIo* io, int phase) { return ip_word(io, IP_PHASE_OFF + phase * 4, 0); }

static bool ip_control(const IpIo* io, IpControl* c) {
    return io->read(io->ctx, 1, 0, c, sizeof(*c)) && memcmp(c->magic, "CIP1", 4) == 0 &&
           c->crc == ip_crc(c, offsetof(IpControl, crc));
}

/**
 * Chamado pelo bootloader antes de escolher a imagem. Sem pacote armado nao
 * faz nada. Ida -> um boot de teste -> sem confirmacao ate o boot seguinte,
 * volta. false = falhou no meio: chamar de novo tenta continuar.
 */
static bool ip_boot(IpWork* w, const IpIo* io) {
    IpControl c;
    if (!ip_control(io, &c) || ip_phase(io, IP_CONFIRMED) || ip_phase(io, IP_REV_DONE)) return true;
    if (!ip_phase(io, IP_FWD_DONE)) return ip_apply(w, io, &c.fwd, 1 * IP_SECTOR) && ip_set(io, IP_FWD_DONE) &&
                                          ip_set(io, IP_TRIAL);
    if (!ip_phase(io, IP_TRIAL)) return ip_set(io, IP_TRIAL);
    return ip_apply(w, io, &c.rev, 2 * IP_SECTOR) && ip_set(io, IP_REV_DONE);
}
