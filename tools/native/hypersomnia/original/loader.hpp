#pragma once
static void compose(Pose &dst, int frame, int primary, int secondary, int team) {
    int k = 5 * team + (frame % 5);

    __builtin_memcpy(dst, bodies[k], sizeof dst);
    for (int side = 0; side < 2; side++) {
        auto &weapon = heldItems[side ? secondary : primary];
        int cx = Sw / 2 + hands[k][side * 2] - 11, cy = Sh / 2 + hands[k][side * 2 + 1] - 8;
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 32; x++) {
                if (unsigned(cx + x) < Sw && unsigned(cy + y) < Sh && weapon[y][x])
                    dst[cy + y][cx + x] = weapon[y][x];
            }
    }
}
// A ordem de uso preserva as sequencias dos personagens deste passo ate o desenho.
// Quatro vagas extras evitam reler a arma ao alternar com a lamina ou renascer.
static Sequence *recent[MaxBots + 4];
struct Costume {
    Sequence *sequence;
    int primary, secondary, team, last;
    Pose pixels;
    const Pose &get(int frame) {
        if (frame != last) {
            if (sequence) {
                sequence->render(pixels, frame);
                // Reflete no eixo da mira uma vez por pose, sem outra leitura do SD.
                if (primary == -1 && unsigned(secondary) < 40)
                    for (int y = 0; y < Sh / 2; ++y)
                        std::swap(pixels[y], pixels[Sh - 1 - y]);
            } else
                compose(pixels, frame, primary, secondary, team);
            last = frame;
        }
        return pixels;
    }
};
static Costume costumes[MaxBots];
static void resetPoses() {
    for (unsigned i = 0; i < sizeof sequences / sizeof *sequences; i++) {
        sequences[i].index = -1;
        recent[i] = &sequences[i];
    }
    for (auto &c : costumes)
        c.last = -1;
}
static bool equip(CelerIO &io, int slot, int id, int team, int second = -1) {
    if (unsigned(team) > 1 || unsigned(slot) >= MaxBots)
        return false;
    auto &c = costumes[slot];
    if (c.primary != id || c.secondary != second || c.team != team)
        c.last = -1;
    c.primary = id;
    c.secondary = second;
    c.team = team;
    if (unsigned(id) < 40 && unsigned(second) < 40) {
        c.sequence = nullptr;
        return true;
    }
    if (id == -1 && unsigned(second) < 40)
        id = second;
    int item = id == BombId ? 40 : (unsigned(id) < 40 ? id : 41);
    int index = 2 * item + team;
    unsigned i = 0;
    while (i + 1 < sizeof recent / sizeof *recent && recent[i]->index != index)
        ++i;
    auto *seq = recent[i];
    if (seq->index != index) {
        if (!seq->read(io, poses[index]))
            return false;
        seq->index = index;
    }
    for (; i > 0; --i)
        recent[i] = recent[i - 1];
    c.sequence = recent[0] = seq;
    return true;
}
static bool configure(unsigned arg) {
    unsigned mode = arg >> 12, weapon = (arg >> 3) & 31;
    if (mode > QuickTest || (mode == QuickTest && (!hasTest || (arg & 3072))) ||
        ((arg >> 9) & 7) > MaxBots / 2 || (arg & 3) >= 3 || weapon > 28 || (mode == PcDefusal && weapon))
        return false;
    options = arg;
    return true;
}
static bool loadAssets(CelerIO &io) {
    mixer::bank.reset(nullptr, 0);
    auto &scene = storage->data;
    auto file = maps[options & 3];
    if (file.size > sizeof(scene))
        return false;
    char *payload = reinterpret_cast<char *>(storage) + sizeof(*storage) - file.size;
    if (io.open(io.ctx, file.name) != int(file.size) ||
        io.read(io.ctx, 0, payload, file.size) != int(file.size))
        return false;
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < file.size; ++i)
        hash = (hash ^ uint8_t(payload[i])) * 16777619u;
    if (hash != file.hash || LZ4_decompress_safe(payload, reinterpret_cast<char *>(&scene), file.size,
                                                 sizeof scene) != sizeof scene)
        return false;
    auto &l = scene.level;
    unsigned used = 0;
    if (l.width < 4 * W || l.height < 4 * H || l.width > 9000 || l.height > 9000 || scene.scale < 4 ||
        !scene.ground.valid(scene.w, scene.h, &used) || scene.w * unsigned(scene.scale) < l.width ||
        scene.h * unsigned(scene.scale) < l.height)
        return false;
    if (options & 256)
        mixer::bank.reset(scene.ground.bytes + used, sizeof(scene.ground.bytes) - used);
    storage->window.reset();
    maskX = maskY = -1;
    l.weapon = (options >> 3) & 31;
    l.team = (options >> 2) & 1;
    l.mode = options >> 12;
    if (l.mode == QuickTest) {
        l.quota = 1;
    } else if (l.mode == PcDefusal) {
        l.seconds = file.pcSeconds;
    } else if (l.mode != Defusal) {
        l.quota = MaxBots;
        l.weapon = 0;
    }
    int size = (options >> 9) & 7;
    if (size && l.mode != QuickTest)
        l.quota = 2 * size;
    if (io.yieldCPU)
        io.yieldCPU();
    if (io.open(io.ctx, "/sd/hypercore/equipment.hc") != BankSize)
        return false;
    resetPoses();
    return equip(io, 0, l.weapon ? l.weapon - 1 : 4 + l.team, l.team);
}
