#pragma once
// Banco mono em 14700 Hz. As vozes compartilham o mesmo cache mesmo em rajadas.
namespace mixer {
struct Clip {
    unsigned id, size, last;
    int8_t data[21000];
};
struct Voice {
    Clip *clip;
    unsigned pos, pitch;
    int gain;
};
// Dividir o banco entre BSS e scratch reduz o maior bloco contiguo.
// A ordem de busca e desempate do LRU continua a mesma.
constexpr unsigned ClipCount = 8, ScratchClips = 3;
static Clip local[ClipCount - ScratchClips];
static Clip *extra;
static Clip &cached(unsigned i) {
    return i < ClipCount - ScratchClips ? local[i] : extra[i - (ClipCount - ScratchClips)];
}
// O fim livre do piso guarda copias de amostras ja lidas do SD. As vozes
// continuam apontando para Clip, mesmo se o anel substituir essas copias.
struct SampleBank {
    static constexpr unsigned Entries = sizeof(sounds) / sizeof(Slice);
    uint8_t *data;
    unsigned capacity, cursor, offsets[Entries]; // posicao + 1, zero indica ausente

    void reset(uint8_t *start, unsigned bytes) {
        data = start;
        capacity = bytes;
        cursor = 0;
        __builtin_memset(offsets, 0, sizeof offsets);
    }
    bool load(CelerIO &io, unsigned id, Clip &dst) {
        auto piece = sounds[id];
        if (offsets[id]) {
            __builtin_memcpy(dst.data, data + (offsets[id] - 1), piece.size);
            return true;
        }
        if (io.read(io.ctx, piece.offset, dst.data, piece.size) != int(piece.size))
            return false;
        // Minilab nao comporta nem dois clipes longos. Evite copiar ali.
        if (capacity < 2 * sizeof(Clip::data))
            return true;
        if (piece.size > capacity - cursor)
            cursor = 0;
        const unsigned end = cursor + piece.size;
        for (unsigned i = 0; i < Entries; ++i) {
            if (!offsets[i])
                continue;
            unsigned start = offsets[i] - 1;
            if (start < end && start + sounds[i].size > cursor)
                offsets[i] = 0;
        }
        __builtin_memcpy(data + cursor, dst.data, piece.size);
        offsets[id] = cursor + 1;
        cursor = end;
        return true;
    }
};
static SampleBank bank;
static Voice voices[6];
static unsigned count, clockTick, tenths;
static void stop() {
    tenths = 0;
    for (auto &v : voices)
        v = {};
}
static void play(const Frame &s, CelerIO &io) {
    int replacements = 0;
    for (unsigned i = 0; i < s.events; i++) {
        auto cue = s.cues[i];
        if (cue.id >= sizeof(sounds) / sizeof(Slice) || !cue.pitch || !cue.gain)
            continue;
        auto piece = sounds[cue.id];
        if (!piece.size || piece.size > sizeof(Clip::data))
            continue;
        Voice *slot = voices;
        for (auto &v : voices) {
            if (!v.clip) {
                slot = &v;
                break;
            }
            if (v.gain < slot->gain || (v.gain == slot->gain && v.pos > slot->pos))
                slot = &v;
        }
        if (slot->clip && slot->gain > cue.gain)
            continue;
        Clip *clip = nullptr;
        for (unsigned j = 0; j < ClipCount; ++j) {
            auto &c = cached(j);
            if (c.size && c.id == cue.id) {
                clip = &c;
                break;
            }
            bool busy = false;
            for (auto &v : voices)
                if (v.clip == &c)
                    busy = true;
            if (!busy && (!clip || c.last < clip->last))
                clip = &c;
        }
        if (!clip)
            continue;
        if (!clip->size || clip->id != cue.id) {
            // Mesmo limite por passo com ou sem a segunda camada.
            if (replacements++ >= 2)
                continue;
            clip->size = 0;
            if (!bank.load(io, cue.id, *clip))
                continue;
            clip->size = piece.size;
            clip->id = cue.id;
        }
        clip->last = ++clockTick;
        *slot = {clip, 0, cue.pitch, cue.gain};
        ++count;
    }
}
// O PCM ocupa o inicio da scratch, antes do mapa.
static unsigned render(int16_t *out, unsigned ms) {
    // 44,1 amostras por ms. Guarde o resto entre blocos do mesmo fluxo.
    unsigned total = std::min(ms, 60u) * 441 + tenths;
    unsigned n = total / 10;
    tenths = total % 10;
    Voice *active[sizeof(voices) / sizeof(*voices)];
    unsigned used = 0;
    for (auto &v : voices)
        if (v.clip)
            active[used++] = &v;
    unsigned i = 0;
    for (; used && i < n; i++) {
        int sum = 0;
        for (unsigned j = used; j;) {
            auto &v = *active[--j];
            int x = v.clip->data[v.pos / 384];
            sum += x * (x < 0 ? -x : x) * v.gain;
            v.pos += v.pitch;
            if (v.pos >= v.clip->size * 384) {
                v = {};
                active[j] = active[--used];
            }
        }
        out[i] = int16_t(std::clamp(sum / 192, -32768, 32767));
    }
    std::fill(out + i, out + n, int16_t{0});
    return n * 2;
}
} // namespace mixer
