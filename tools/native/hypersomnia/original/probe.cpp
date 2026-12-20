// Teste integrado com o mesmo carregador LZ4, modulo de video e servico da placa.
#include "view.cpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <future>
#include <vector>
extern "C" unsigned hyper_call(void *, int, void *);
static std::vector<char> blob;
static std::string folder;
static bool broken;
static unsigned reads;
static unsigned audioReads;
static void testFlashPixels() {
    using namespace rv_display;
    const auto saved = layer;
    for (auto &band : layer.tiles)
        band = ~0u;
    // Luz vermelha, parede a esquerda e apenas um pixel na linha de visao.
    auto &lights = state.lights;
    lights = {};
    lights.count = 1;
    lights.data[0] = {{1600, 1600}, 128, 0xf800, 1, 255, .5f};
    lights.edges[0] = {{2112, 1088}, {2112, 2112}};
    std::memset(canvas, 0, sizeof canvas);
    state.sight.active = 1;
    *mask = {};
    mask->bits[100][3] = 1u << 7;
    drawFlashes();
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            assert(bool(frame[y][x]) == (x == 103 && y == 100));
    assert(mask->seen(103, 100) && !mask->seen(104, 100));
    state.sight.active = 0;
    drawFlashes();
    assert(frame[100][103] == 0xf800 && frame[100][104] && !frame[100][96] && !frame[100][132]);
    assert(illuminate(0xf81f, 0xf81f) == 0xf81f && illuminate(0x07e0, 0x07e0) == 0x07e0);
    lights = {};
    *mask = {};
    layer = saved;
    printf("Luz do disparo, sombra, visao e saturacao RGB565 OK\n");
}
static void testHudPixels() {
    using namespace rv_display;
    const auto saved = layer;
    for (auto &band : layer.tiles)
        band = ~0u;
    // Todas as cores nas duas metades da palavra e sentinelas nas extremidades.
    for (int first : {0, 1})
        for (int width : {W, W - 1, W - 2}) {
            if (first + width > W)
                continue;
            for (int j = 0; j < 256; ++j)
                for (int i = 0; i < W; ++i)
                    frame[j][i] = j * 256 + i / 2;
            panel(first, 0, width, 256);
            for (int j = 0; j < 256; ++j)
                for (int i = 0; i < W; ++i) {
                    int c = j * 256 + i / 2;
                    if (i >= first && i < first + width)
                        c = ((c & 0xe79c) >> 2) + 0x0842;
                    assert(frame[j][i] == c);
                }
        }
    // A escala dupla usa o desenho recortado original, ponto a ponto.
    constexpr char text[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    rect(0, 0, W, 24, Black);
    label(0, 0, text, Gold);
    label(0, 8, text, Gold, 2);
    for (int y = 0; y < 14; ++y)
        for (int x = 0; x < 432; ++x)
            assert(frame[y / 2][x / 2] == frame[8 + y][x]);
    layer = saved;
    puts("Painel RGB565, 65536 cores, larguras pares e impares e 36 glifos OK");
}
static int32_t open_scene(void *, const char *path) {
    blob.clear();
    if (!path)
        return 0;
    assert(!std::strncmp(path, "/sd/hypercore/", 14));
    std::ifstream input(folder + "/" + (path + 14), std::ios::binary);
    blob.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    assert(!blob.empty());
    if (broken)
        blob[1] ^= 1;
    return int32_t(blob.size());
}
static int32_t read_scene(void *, uint32_t offset, void *dst, uint32_t size) {
    ++reads;
    for (const auto &sound : sounds)
        if (sound.offset == offset && sound.size == size) {
            ++audioReads;
            break;
        }
    if (offset > blob.size() || size > blob.size() - offset)
        return -1;
    std::memcpy(dst, blob.data() + offset, size);
    return int32_t(size);
}
static void testSampleBank(CelerIO &io) {
    // Os blocos podem estar fora de ordem. O ultimo do diretorio nao
    // necessariamente determina onde acaba a parte ocupada do piso.
    auto &ground = storage->data.ground;
    constexpr unsigned limit = sizeof ground.bytes - 42013;
    ground.directory[0] = limit - 256;
    ground.directory[1] = (1u << 24) | 2;
    unsigned used = 0;
    assert(ground.valid(32, 16, &used) && used == limit);
    ground.directory[1] = sizeof ground.bytes - 255;
    assert(!ground.valid(32, 16, &used));
    std::memset(ground.bytes, 0xa5, sizeof ground.bytes);
    mixer::SampleBank bank{};
    mixer::Clip clip{};
    bank.reset(ground.bytes + limit, sizeof ground.bytes - limit);
    assert(io.open(io.ctx, "/sd/hypercore/equipment.hc") == BankSize);
    unsigned wraps = 0;
    for (unsigned id = 0; id < bank.Entries; ++id) {
        auto piece = sounds[id];
        if (!piece.size)
            continue;
        auto pos = bank.cursor;
        assert(bank.load(io, id, clip));
        wraps += bank.cursor < pos;
        auto previous = reads;
        std::memset(clip.data, 0, sizeof clip.data);
        assert(bank.load(io, id, clip) && previous == reads);
        assert(!std::memcmp(clip.data, blob.data() + piece.offset, piece.size));
        for (unsigned i = 0; i < bank.Entries; ++i)
            if (bank.offsets[i])
                assert(!std::memcmp(bank.data + (bank.offsets[i] - 1), blob.data() + sounds[i].offset,
                                    sounds[i].size));
    }
    assert(wraps && bank.cursor <= bank.capacity);
    for (unsigned i = 0; i < limit; ++i)
        assert(ground.bytes[i] == 0xa5);
    blob.clear();
    bank.reset(ground.bytes + limit, sizeof ground.bytes - limit);
    assert(!bank.load(io, 1, clip) && !bank.offsets[1] && bank.cursor == 0);
    printf("Cache de som, %u voltas sem alterar o piso, falha de leitura OK\n", wraps);
}
static void testPoses(CelerIO &io) {
    assert(io.open(io.ctx, "/sd/hypercore/equipment.hc") == BankSize);
    resetPoses();
    static Pose reference[8];
    unsigned area = 0;
    // Verifica todas as linhas, inclusive pixels transparentes entre os bracos.
    for (int base = 0; base < 84; base += MaxBots) {
        for (int j = 0; j < MaxBots && base + j < 84; ++j) {
            int item = (base + j) / 2;
            assert(equip(io, j, item == 40 ? BombId : item, (base + j) % 2));
        }
        for (int j = 0; j < MaxBots && base + j < 84; ++j) {
            auto s = poses[base + j];
            assert(LZ4_decompress_safe(blob.data() + s.offset, reinterpret_cast<char *>(reference), s.size,
                                       sizeof reference) == sizeof reference);
            for (int k = 0; k < 8; ++k) {
                assert(!std::memcmp(costumes[j].get(k), reference[k], sizeof(Pose)));
                int r = costumes[j].sequence->radius[k];
                assert(r >= 13 && r <= 32);
                area += (2 * r + 1) * (2 * r + 1);
                // O menor modulo do eixo Q8 truncado e maior que 254.
                for (int y = 0; y < Sh; ++y)
                    for (int x = 0; x < Sw; ++x)
                        if (reference[k][y][x] && r < 32) {
                            int dx = std::max(Sw / 2 - x, x + 1 - Sw / 2);
                            int dy = std::max(Sh / 2 - y, y + 1 - Sh / 2);
                            assert((dx * dx + dy * dy) * 256 * 256 < (r + 1) * (r + 1) * 254 * 254);
                        }
            }
        }
    }
    for (int team = 0; team < 2; ++team) {
        for (int id = 0; id < 40; ++id) {
            assert(equip(io, 0, id, team));
            unsigned before = reads;
            for (int k = 0; k < 8; ++k) {
                assert(equip(io, 0, id, team));
                std::memcpy(reference[k], costumes[0].get(k), sizeof(Pose));
                assert(equip(io, 0, -1, team, id));
                auto &left = costumes[0].get(k);
                for (int y = 0; y < Sh; ++y)
                    assert(!std::memcmp(left[y], reference[k][Sh - 1 - y], sizeof left[y]));
                assert(reads == before);
            }
        }
    }
    puts("640 poses na mao esquerda sem releitura");
    resetPoses();
    reads = 0;
    for (int i = 0; i < 100; ++i) {
        assert(equip(io, 0, i % 2 ? 32 : 12, 0));
        assert(equip(io, 1, i % 2 ? 12 : 32, 0));
        assert(costumes[0].sequence != costumes[1].sequence);
        assert(std::memcmp(costumes[0].get(0), costumes[1].get(0), sizeof(Pose)));
    }
    assert(reads == 2);
    printf("Area das poses %u de %u pixels\n", area, 672 * 65 * 65);
    printf("672 poses identicas, 100 alternancias em dois personagens, %u leituras do banco\n", reads);
    assert(!equip(io, MaxBots, 0, 0) && !equip(io, 0, 0, -1));
    resetPoses();
    blob.clear();
    assert(!equip(io, 0, 0, 0));
}
alignas(16) static uint8_t work[ScratchKB * 1024];
static uint16_t pixels[2 * W * 2 * H];
// Roda o solver em outra thread com a mesma barreira da tarefa do firmware.
static std::future<unsigned> pendingStep;
static bool legacy, gaitOnly, feedOnly, practiceOnly, beltOnly, recallOnly, waterOnly, particlesOnly;
static int simulatedItems = -1;
static unsigned workerCall(void *token, int cmd, void *arg) {
    if (cmd == backpack::Read && simulatedItems >= 0) {
        assert(!pendingStep.valid());
        if (!simulatedItems)
            return 0; // Firmware com camera e sem consulta de mochila.
        auto &p = *static_cast<backpack::Page *>(arg);
        p.total = simulatedItems;
        for (unsigned i = 0; i < backpack::Cells; ++i)
            p.rows[i].item = (p.offset + i) % 28;
        return backpack::Version;
    }
    if (legacy && cmd == gait::Query)
        return 0;
    if (gaitOnly && cmd == feed::Query)
        return 0;
    if (feedOnly && cmd == spectate::Query)
        return 0;
    if (practiceOnly && cmd == belt::Query)
        return 0;
    if (beltOnly && cmd == recall::Query)
        return 0;
    if (recallOnly && cmd == aquarium::Query)
        return 0;
    if (waterOnly && cmd == sparks::Query)
        return 0;
    if (particlesOnly && cmd == muzzle::Query)
        return 0;
    assert(!particlesOnly || cmd < muzzle::Query);
    assert(!waterOnly || cmd < sparks::Query);
    assert(!recallOnly || cmd < aquarium::Query);
    assert(!beltOnly || cmd < recall::Query);
    assert(!practiceOnly || cmd < belt::Query);
    assert(!legacy || cmd < gait::Query);
    assert(!gaitOnly || cmd < feed::Query);
    assert(!feedOnly || cmd < spectate::Query);
    if (cmd == 3 || cmd == gait::Dispatch || cmd == feed::Dispatch || cmd == spectate::Dispatch ||
        cmd == belt::Dispatch || cmd == aquarium::Dispatch || cmd == sparks::Dispatch || cmd == muzzle::Dispatch) {
        assert(!pendingStep.valid());
        pendingStep = std::async(std::launch::async, hyper_call, token, cmd - 1, arg);
        return 1;
    }
    if (cmd == 4)
        return pendingStep.get();
    if (cmd == -1 && pendingStep.valid())
        pendingStep.get();
    assert(!pendingStep.valid());
    return hyper_call(token, cmd, arg);
}
// Usa o desenho de um personagem carregado da arena, inclusive sua sombra.
// O centro oculto tambem precisa suprimir a barra de vida inteira.
static void checkOpponent() {
    using namespace rv_display;
    auto initial = state;
    assert(state.actors >= 2 && state.sight.active);
    auto &rival = state.actor[1];
    rival.x = 1024;
    rival.y = 600;
    rival.team = !state.actor[0].team;
    rival.hp = 100;
    layer = {};
    maskX = maskY = 0;
    state.sight.count = 0;
    mask->build(state.sight);
    auto draw = [&](bool clip) {
        for (auto &band : layer.tiles)
            band = ~0u;
        std::memset(canvas, 0, sizeof canvas);
        actor(1);
        int touched = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (canvas[y][x]) {
                    if (clip)
                        assert(mask->seen(x, y));
                    ++touched;
                }
        return touched;
    };
    state.steps[1] = {256, 0, 0, 0, 4, 0};
    assert(!draw(true));
    rival.team = state.actor[0].team;
    assert(draw(false) > 0);
    unsigned visible = 0;
    for (int y = -13; y <= 13; ++y)
        for (int x = -13; x <= 13; ++x) {
            auto c = footPixel(state.steps[1], x, y);
            if (c && canvas[150 + y][256 + x] == c)
                ++visible;
        }
    assert(visible);
    state.mode = GunFree;
    assert(!draw(true));
    for (int i = 0; i < H; ++i)
        mask->bits[i][8] = ~1u;
    assert(!mask->seen(256, 150) && draw(true) > 0);
    state = initial;
    mask->build(previousSight);
    layer = {};
    printf("Recorte de adversario, aliado e modo individual OK\n");
}
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    folder = argv[1];
    HyperIO api{};
    api.io.magic = CELER_IO_V1;
    api.io.size = sizeof(api);
    api.io.ctx = &api;
    api.io.open = open_scene;
    api.io.read = read_scene;
    api.io.forkFrame = [](void *, void (*fn)(void *), void *arg) {
        fn(arg);
        return 1;
    };
    api.io.joinFrame = [](void *) {};
    api.call = workerCall;
    auto call = [](int op, uintptr_t arg = 0) { return core_hyper(work, op, arg); };
    std::memcpy(work, &api, sizeof(api));
    assert(!call(-5, ScratchKB));
    api.tag = HyperTag;
    std::memcpy(work, &api, sizeof(api));
    assert(!call(-5, ScratchKB - 1));
    legacy = true;
    // A scratch pode conter lixo. O LZ4 do mapa nao pode atingir os clipes.
    std::memset(work + AudioSpace, 0xa5, sizeof(work) - AudioSpace);
    assert(call(-5, ScratchKB) && !hasGait);
    for (unsigned j = 0; j < mixer::ScratchClips; ++j) {
        auto &clip = mixer::extra[j];
        assert(!clip.id && !clip.size && !clip.last);
        clip.last = j + 1;
    }
    assert(call(-1, 5 << 9) && call(30) && call(512) && call(-15) && call(-8));
    for (unsigned j = 0; j < mixer::ScratchClips; ++j)
        assert(mixer::extra[j].last == j + 1);
    legacy = false;
    gaitOnly = true;
    std::memcpy(work, &api, sizeof(api));
    assert(call(-5, ScratchKB) && hasGait && !hasFeed);
    assert(call(-1, 5 << 9) && call(30) && call(512) && call(-15) && call(-8));
    gaitOnly = false;
    feedOnly = true;
    std::memcpy(work, &api, sizeof(api));
    assert(call(-5, ScratchKB) && hasFeed && !hasCamera && !call(-32) && !call(-7, QuickTest << 12));
    assert(call(-1, 5 << 9) && call(30) && call(512) && call(-15) && call(-8));
    feedOnly = false;
    practiceOnly = true;
    std::memcpy(work, &api, sizeof(api));
    assert(call(-5, ScratchKB) && hasTest && !hasBelt && stepCommand == spectate::Step);
    assert(call(-1, 5 << 9) && call(30) && call(512) && call(-15));
    assert(call(-18, 0) && state.request < SelectSecond && call(30) && call(-8));
    practiceOnly = false;
    beltOnly = true;
    std::memcpy(work, &api, sizeof(api));
    assert(call(-5, ScratchKB) && hasBelt && !hasRecall && !call(-33));
    assert(call(-1, 0) && call(30) && call(-18, 11));
    for (int i = 0; i < 15; ++i)
        assert(call(30));
    assert(state.actor[0].weapon < 0 && call(-18, 10));
    for (int i = 0; i < 15; ++i)
        assert(call(30));
    assert(state.actor[0].weapon == 4 && call(-8));
    beltOnly = false;
    recallOnly = true;
    std::memcpy(work, &api, sizeof(api));
    assert(call(-5, ScratchKB) && hasRecall && !hasWater);
    assert(call(-1, 2) && call(30) && !state.water.count && call(-8));
    recallOnly = false;
    waterOnly = true;
    std::memcpy(work, &api, sizeof(api));
    assert(call(-5, ScratchKB) && hasWater && !hasParticles);
    assert(call(-1, 2) && call(30) && state.water.count == 40 && !state.particles.count && call(-8));
    waterOnly = false;
    particlesOnly = true;
    std::memcpy(work, &api, sizeof(api));
    assert(call(-5, ScratchKB) && hasParticles && !hasLights);
    assert(call(-1, 2) && call(30) && state.water.count == 40 && !state.lights.count && call(-8));
    particlesOnly = false;
    std::memcpy(work, &api, sizeof(api));
    assert(call(-5, ScratchKB) && hasGait && hasFeed && hasCamera && hasBelt);
    assert(hasRecall && hasWater && hasParticles && hasLights && call(-33) == recall::Version);
    assert(call(-24) == 15);
    testFlashPixels();
    testHudPixels();
    for (int i = 0; i < 256; ++i)
        storage->data.palette[i] = i * 251;
    rv_display::lightPalette();
    for (unsigned i = 0; i < sizeof storage->window.pixels; ++i)
        storage->window.pixels[i] = uint8_t(i + i / 256);
    for (int scale : {4, 5, 6, 7, 8, 12, 16, 65535})
        for (int origin = 0; origin <= 2250 - H; ++origin) {
            mapAxis<TerrainWindow::Width, 1>(cols, origin, scale);
            mapAxis<TerrainWindow::Height, TerrainWindow::Width>(rows, origin, scale);
            for (int i = 0; i < W; ++i)
                assert(cols[i] == (4 * (origin + i) / scale) % TerrainWindow::Width);
            for (int i = 0; i < H; ++i)
                assert(rows[i] ==
                       unsigned((4 * (origin + i) / scale) % TerrainWindow::Height * TerrainWindow::Width));
            storage->data.scale = scale;
            maskX = maskY = origin;
            for (unsigned light : {0u, ~0u, 0xaaaaaaaaU, 0x0000ffffU, 0x80000001U}) {
                for (auto &word : mask->bits[0])
                    word = light;
                for (int x = 0; x < W; x += 16) {
                    unsigned seen = 0;
                    floorTile(x, 0, floorColors, [&](int k, uint16_t c) {
                        assert(k >= x && k < x + 16 && c == floorSample(k + origin, origin));
                        seen |= 1u << (k - x);
                    });
                    assert(seen == 65535);
                    seen = 0;
                    floorTile(x, 0, floorPairs, [&](int k, uint32_t pair) {
                        assert(k >= x && k < x + 16);
                        auto c = __builtin_bswap16(floorSample(k + origin, origin));
                        assert(pair == c * 0x10001u);
                        seen |= 1u << (k - x);
                    });
                    assert(seen == 65535);
                }
            }
        }
    *mask = {};
    printf("Piso com oito escalas, 1951 origens e cinco mascaras de luz OK\n");
    testSampleBank(api.io);
    testPoses(api.io);
    broken = true;
    assert(!call(-1));
    broken = false;
    assert(!call(-1, 3) && !call(-7, 29 << 3));
    unsigned phases[2]{}, flips = 0;
    for (int map = 0; map < 3; map++) {
        unsigned opt = 256 | map | ((map % 2) << 2);
        assert(call(-7, opt));
        CelerScreen menuScreen{pixels, 2 * W, 2 * W, 2 * H, 0, 1, nullptr, nullptr};
        assert(call(-2, reinterpret_cast<uintptr_t>(&menuScreen)));
        assert(call(-1, opt));
        static PackedAtlas loadedAtlas;
        std::memcpy(&loadedAtlas, &storage->data, sizeof loadedAtlas);
        assert(call(-9, 1000) == 5292);
        assert(!hyper_call(work, 2, &state));
        CelerScreen screen{pixels, 2 * W, 2 * W, 2 * H, 0, 1, nullptr, nullptr};
        int x = 0, ammo = 0, beforeReload = 0;
        bool moved = false, fired = false, reloaded = false, scored = false;
        bool audible = false;
        unsigned missiles = 0;
        assert(call(30));
        assert(state.gear.freeze == 10 && state.gear.in_zone);
        while (state.gear.freeze > 0 && call(-3) < 400)
            assert(call(30));
        assert(state.gear.freeze == 0);
        if (!map)
            checkOpponent();
        unsigned peak = 0;
        unsigned pre = call(-3);
        unsigned pcmBytes = 0, pcmMs = 0;
        for (int i = 0; i < 6000; i++) {
            unsigned keys = ((i % 300 < 50) ? 2 : 0) | ((i % 300 > 5 && i % 300 < 13) ? 16 : 0) |
                            ((i % 300 == 55) ? 32 : 0);
            if (keys & 16)
                keys |= (446u << 9) | (150u << 18);
            assert(call(30, keys));
            assert(!state.sight.overflow);
            peak = std::max(peak, unsigned(state.sight.count));
            assert(state.actors <= MaxBots && state.missiles <= Shots);
            for (unsigned j = 0; j < state.actors; ++j) {
                auto &p = state.steps[j];
                assert(p.phase < gait::Frames && (state.actor[j].hp > 0 || !p.phase));
                if (!p.phase)
                    continue;
                int length = p.ux * p.ux + p.uy * p.uy;
                assert(length >= 254 * 254 && length <= 256 * 256);
                phases[p.flags & gait::Pose::Strafe] |= 1u << p.phase;
                flips |= p.flags;
            }
            if (i < 200) {
                unsigned n = call(-9, 33);
                pcmBytes += n;
                pcmMs += 33;
                assert(pcmBytes == 2 * (pcmMs * 441 / 10));
                for (unsigned j = 0; j < n; ++j)
                    audible |= work[j] != 0;
            }
            auto &p = state.actor[0];
            if (!i) {
                assert(state.actors >= 2);
                x = p.x;
                ammo = p.ammo;
                assert(ammo > 0);
            }
            if (i < 50) {
                moved |= x != p.x;
                fired |= p.ammo > 0 && p.ammo < ammo;
            }
            if (i == 54)
                beforeReload = p.ammo;
            // A camara pode estar vazia apos a troca do carregador.
            if (i > 55 && i < 180 && state.round == 0 && p.ammo > beforeReload && beforeReload > 0)
                reloaded = true;
            scored |= state.round > 0 && (state.score[0] + state.score[1]) > 0;
            missiles += state.missiles;
            if (i % 100 == 0) {
                assert(call(-2, reinterpret_cast<uintptr_t>(&screen)));
                assert(call(30, 1u << 31));
                pcmBytes = pcmMs = 0;
                assert(call(-3) == pre + unsigned(i + 1));
                assert(call(-2, reinterpret_cast<uintptr_t>(&screen)));
            }
        }
        printf("mapa=%d movimento=%d tiros=%d recarga=%d placar=%d projeteis=%u som=%d eventos=%u\n", map,
               moved, fired, reloaded, scored, missiles, audible, call(-10));
        printf("Pico de setores no mapa %d: %u\n", map, peak);
        assert(peak > 0 && peak < MaxSight);
        assert(moved && fired && reloaded && scored && missiles && audible && call(-10));
        assert(call(30 | 256) && call(-3) == pre + 6002);
        // O conversor mede o ultimo byte usado em cada um dos tres pisos.
        constexpr unsigned ends[] = {570315, 254397, 356193};
        unsigned end = ends[map];
        unsigned freeBytes = sizeof loadedAtlas.ground.bytes - end;
        assert(mixer::bank.data == storage->data.ground.bytes + end && mixer::bank.capacity == freeBytes);
        if (map) {
            assert(mixer::bank.cursor);
            std::memcpy(loadedAtlas.ground.bytes + end, mixer::bank.data, freeBytes);
        } else
            assert(!mixer::bank.cursor);
        assert(!std::memcmp(&loadedAtlas, &storage->data, sizeof loadedAtlas));
        assert(call(-8));
        assert(!hyper_call(&api, 2, &state));
    }
    assert(phases[0] == 30 && phases[1] == 30 && flips == 7);
    printf("Passadas frontal e lateral, oito poses e inversoes OK\n");
    auto touch = [&](int x, int y) { return call(-11, x | (y << 9)); };
    CelerScreen panel{pixels, 2 * W, 2 * W, 2 * H, 0, 1, nullptr, nullptr};
    assert(call(-20, 1 << 18));
    assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
    assert(call(-20, 3 << 18));
    assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
    assert(call(-20, 0));
    assert(!call(-28, 5) && !call(-28, 23) && !call(-29, 10) && !call(-29, 65536));
    for (int tab = 0; tab <= 4; ++tab) {
        for (int k = 0; k < 10; ++k)
            assert(call(-29, k | ((tab ? (k == 3 ? 69 : k == 4 ? 44 : 26 + k) : k % 3) << 8)));
        for (int status : {0, 512, 1024, 2560, 4096}) {
            assert(call(-28, (tab ? 3 : 1) | (tab << 2) | status));
            assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        }
    }
    assert(call(-28) && !rv_display::settingsView);
    printf("Painel de toque, quatro abas de teclado e validacao de limites OK\n");
    // A ordem da mochila muda quando o jogador saca uma arma. A barra
    // segue a chegada dos objetos e troca posicoes pelo solver do jogo.
    for (int team : {0, 1}) {
        auto &g = state.gear;
        auto step = [&] {
            for (int i = 0; i < 8; ++i)
                assert(call(30));
        };
        auto item = [&](int key) {
            int slot = g.hotSlot(key);
            assert(slot >= 0 && slot < g.count);
            return g.item[slot];
        };
        int blade = team ? 30 : 32, pistol = team ? 5 : 4;
        assert(call(-1, team << 2));
        step();
        assert(g.hotCount() == 2 && item(0) == blade && item(1) == pistol);
        assert(call(-23, 225) == 1 && call(-23, 280) == 2 && !call(-23, 316));
        {
            using namespace rv_display;
            simulatedItems = 0;
            assert(touch(150, 278) == 5 && !detailedBag && bagCount() == g.count);
            assert(!touch(455, 74));
            simulatedItems = 25;
            assert(touch(150, 278) == 5 && bagCount() == 25);
            assert(touch(300, 74) == 6 && inventoryIndex(5) == 17);
            assert(call(-2, reinterpret_cast<uintptr_t>(&panel)) && unchanged(panel));
            assert(touch(300, 74) == 6 && !unchanged(panel) && inventoryIndex(0) == 24);
            assert(inventoryIndex(1) == -1 && touch(231, 137) == 6 && !state.request);
            // Uma arma da pagina 3 e referenciada pelo atalho, nunca pelo
            // indice 24 dentro do vetor legado de 16 itens.
            auto saved = state.bar;
            state.bar.buttons[0] = {24, 24, 1};
            assert(bagKey(75, 137) == 0 && barSlot(0) == 24 && barItem(0) == 24);
            assert(call(-25, 75 | (137 << 9)));
            moveDrag(85, 276);
            assert(call(-27) == 6 && state.request == SwapHot + 1);
            state.request = 0;
            assert(!touch(455, 74) && call(-18, 0) && state.request == belt::Activate);
            state.request = 0;
            state.bar = saved;
            assert(touch(150, 278) == 5 && touch(178, 74) == 6);
            assert(touch(300, 74) == 5 && touch(178, 74) == 6 && bagItems.offset == 24);
            assert(!call(-25, 75 | (137 << 9)));
            assert(touch(153, 277) == 6 && !touch(75, 137) && state.request == backpack::Secondary);
            state.request = 0;
            assert(touch(150, 278) == 5 && touch(178, 74) == 6);
            simulatedItems = -1;
            step();
            assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
            assert(page == 5 && !bagItems.offset && bagCount() == unsigned(g.count + 2));
            const auto &mag = bagItems.rows[g.count];
            assert(mag.item == AmmoId && (mag.flags & backpack::Magazine) && mag.charges);
            assert(!std::strstr(mag.name, " MAG") && mag.name[0]);
            assert(bagItems.rows[g.equipped].charges == state.actor[0].ammo);
            assert(touch(395, 137) == 5 && !state.request && !call(-25, 395 | (137 << 9)));
            assert(!touch(455, 74));
            backpack::Page tail{};
            tail.offset = g.count + 1;
            assert(workerCall(api.io.ctx, backpack::Read, &tail) == backpack::Version);
            assert(tail.total == bagCount() && tail.rows[0].charges == mag.charges && !tail.rows[1].flags);
            state.request = backpack::Primary;
            step();
            assert(state.actor[0].weapon == pistol);
        }
        assert(call(-18, 0));
        step();
        assert(state.actor[0].weapon == blade && item(0) == blade && item(1) == pistol);
        assert(call(-18, 18));
        step();
        assert(state.actor[0].weapon == pistol);
        assert(touch(47, 132) == 1 && touch(83, 205) == 1);
        step();
        assert(g.hotCount() == 3 && item(2) == 6 && item(0) == blade && item(1) == pistol);
        assert(touch(453, 106) == 5 && !call(-23, 240));
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        auto grab = [&] { assert(call(-25, 231 | (137 << 9))); };
        auto move = [&](int x, int y) { assert(call(-26, x | (y << 9))); };
        assert(!call(-25, 370 | (74 << 9)));
        grab();
        move(75, 137);
        assert(!rv_display::unchanged(panel));
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)) && rv_display::unchanged(panel));
        move(76, 137);
        assert(rv_display::unchanged(panel));
        move(330, 279);
        assert(!rv_display::unchanged(panel));
        assert(call(-27) == 5 && !state.request && !rv_display::pending);
        grab();
        move(75, 137);
        assert(call(-27, 1) == 5 && !state.request);
        grab();
        move(75, 137);
        ++state.round;
        assert(call(-27) == 5 && !state.request);
        --state.round;
        grab();
        move(75, 137);
        ++state.actor[0].deaths;
        assert(call(-27) == 5 && !state.request);
        --state.actor[0].deaths;
        grab();
        move(75, 137);
        g.item[0] ^= 1;
        assert(call(-27) == 5 && !state.request);
        g.item[0] ^= 1;
        int equipped = state.actor[0].weapon;
        grab();
        move(75, 137);
        step();
        assert(call(-27) == 5 && state.request == SwapHot + 2);
        step();
        assert(item(0) == 6 && item(2) == blade && state.actor[0].weapon == equipped);
        grab();
        move(42, 276);
        assert(call(-27) == 5 && state.request == SwapHot + 20);
        step();
        assert(item(0) == blade && item(2) == 6);
        assert(touch(370, 74) == 5 && !rv_display::unchanged(panel));
        assert(!call(-25, 231 | (137 << 9)));
        assert(touch(231, 137) == 5 && touch(231, 137) == 5 && !state.request);
        assert(touch(231, 137) == 5 && touch(75, 137) == 5 && state.request == SwapHot + 2);
        step();
        assert(g.hotCount() == 3 && item(0) == 6 && item(1) == pistol && item(2) == blade);
        assert(touch(455, 74) == 0 && !call(-18, 9) && !call(-18, PairHot + 3));
        assert(call(-18, PairHot + 1));
        step();
        assert(state.actor[0].weapon == 6 && state.actor[0].offhand == pistol);
        // Na primeira consulta o PC escolhe a primeira alternativa e guarda
        // as duas maos. As consultas seguintes alternam os pares.
        auto previous = [&](int main, int other) {
            assert(call(-18, 10) && state.request == belt::Previous);
            step();
            assert(state.actor[0].weapon == main && state.actor[0].offhand == other);
        };
        previous(6, -1);
        previous(6, pistol);
        assert(call(-18, 2));
        step();
        assert(state.actor[0].weapon == blade && state.actor[0].offhand == -1);
        previous(6, pistol);
        previous(blade, -1);
        assert(call(-18, 11));
        step();
        assert(state.actor[0].weapon == -1 && state.actor[0].offhand == -1);
        previous(blade, -1);
        previous(-1, -1);
        assert(call(-18, 1));
        step();
        assert(state.actor[0].weapon == pistol && call(-18, 1));
        step();
        assert(state.actor[0].weapon == -1 && state.actor[0].offhand == pistol);
        assert(rv_display::leftOnly(state.actor[0]) && rv_display::shownWeapon(state.actor[0]) == pistol);
        assert(rv_display::shownAmmo(state.actor[0]) == state.actor[0].offAmmo &&
               rv_display::shownAmmo(state.actor[0]) > 0);
        assert(state.bar.primary == -1 && state.bar.secondary == 1);
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        assert(rv_display::hud.fire.data[0] == pistol);
        assert(call(-18, 2));
        step();
        previous(pistol, -1);
        printf("Anterior equipe=%d duas maos, lamina e maos livres OK\n", team);
        assert(call(-8) && call(-1, team << 2));
        step();
        assert(g.hotCount() == 2 && item(0) == blade);
        assert(touch(150, 278) == 5);
        int slot = g.hotSlot(0);
        int x = 75 + 160 * (slot % 3), y = 137 + 35 * (slot / 3);
        assert(call(-25, x | (y << 9)));
        move(x + 7, y);
        assert(!call(-27) && state.request == backpack::Primary + slot);
        step();
        assert(state.actor[0].weapon == blade);
        for (int j = 0; j < 2; ++j) {
            state.request = 37;
            step();
        }
        assert(!state.credits && g.hotCount() == 3 && item(2) == 36);
        int copies = 0;
        for (int j = 0; j < g.count; ++j)
            if (g.item[j] == 36) {
                assert(rv_display::hotKey(j) == 2);
                ++copies;
            }
        assert(copies == 2 && call(-2, reinterpret_cast<uintptr_t>(&panel)));
        assert(touch(150, 278) == 5);
        for (int j = 0; j < g.count; ++j)
            if (g.item[j] == 36) {
                assert(call(-25, (75 + 160 * (j % 3)) | ((137 + 35 * (j / 3)) << 9)));
                move(138, 276);
                assert(call(-27) == 5 && !state.request);
            }
        assert(!touch(455, 74));
        assert(state.bar.count == 3 && state.bar.buttons[2].copies == 2);
        assert(rv_display::visibleKeys() == 4 && call(-23, 345) == 4);
        assert(!call(-18, 3) && !call(-18, PairHot + 3));
        assert(call(-18, 2) == (state.actor[0].weapon != 36 || state.actor[0].offhand >= 0));
        step();
        assert(state.actor[0].weapon == 36);
        assert(call(-18, PairHot + 23) && state.request == PairHot + 22);
        step();
        assert(state.actor[0].weapon == 36 && state.actor[0].offhand == 36);
        assert(state.bar.primary == 2 && state.bar.secondary == 2);
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        for (auto &spell : g.spell)
            spell.reserved = 0;
        assert(g.hotCount() == -1 && !call(-23, 225) && !call(-18, PairHot + 1));
        assert(call(-8));
    }
    printf("Barra PC, duas equipes, arrasto, cancelamento, troca no solver e pilha de granadas OK\n");
    // Mesmo trajeto na mesma arena. No silencio efetivo o eixo pode mudar,
    // mas as pernas ficam no primeiro quadro (transparente).
    for (int quiet : {0, 8192}) {
        assert(call(-1, 512 | (5 << 3)));
        for (int i = 0; i < 8; ++i)
            assert(call(30));
        assert(!state.steps[0].phase);
        int start = state.actor[0].x;
        unsigned visible = 0;
        for (int i = 0; i < 24; ++i) {
            assert(call(30 | quiet, 2));
            visible += state.steps[0].phase != 0;
        }
        assert(state.actor[0].x > start && (quiet ? !visible : visible > 0));
        assert(call(-8));
    }
    printf("Jogador parado, caminhada e silencio OK\n");
    assert(call(-1, 512));
    for (int i = 0; i < 301; i++)
        assert(call(30));
    assert(call(30 | 2048, (360u << 9) | (208u << 18)));
    assert(state.dx == 416 && state.dy == -192);
    assert(call(30 | 8192, 2));
    assert((call(-19) >> 24) == 1);
    assert(call(30, 2));
    assert((call(-19) >> 24) == 0);
    for (int i = 0; i < 12; ++i)
        assert(call(30, 2));
    int x0 = state.actor[0].x;
    int stamina = state.stamina;
    for (int i = 0; i < 5; i++)
        assert(call(30 | 4096, 2));
    printf("Impulso x=%d para %d CP=%d%% para %d%% recarga=%u ms\n", x0, state.actor[0].x, stamina,
           state.stamina, state.dashMs);
    assert(state.actor[0].x > x0 && state.dashMs && state.stamina < stamina &&
           (call(-19) & 65535) == state.dashMs);
    auto tick = state.tick;
    assert(call(30 | (1 << 20)) && showScores && !paused && state.tick == tick + 1);
    assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
    assert(!call(-18, 20) && call(-18, 11));
    for (int i = 0; i < 45; i++)
        assert(call(30));
    assert(state.actor[0].weapon == -1 && !showScores && call(-18, 10));
    for (int i = 0; i < 45; i++)
        assert(call(30));
    assert(state.actor[0].weapon == 32); // Primeira alternativa do cliente a partir de maos livres.
    assert(call(-8));
    // O mesmo comando de toque chega ao Cosmos, volta pelo Frame e passa pelo raster.
    for (int action : {340, 441}) {
        assert(call(-1, 512));
        for (int i = 0; i < 301; i++)
            assert(call(30));
        assert(touch(150, 280) == 5 && touch(action, 276) == 0);
        assert(call(30) && state.looseCount == 1 && state.loose[0].item == 4);
        assert(state.gear.hotCount() == 1 && state.gear.item[state.gear.hotSlot(0)] == 32);
        int startX = state.actor[0].x;
        int range = 0;
        bool air = false;
        for (int i = 0; i < 49; ++i) {
            assert(state.looseCount == 1 && state.actor[0].weapon == -1);
            const auto &item = state.loose[0];
            int dx = item.x - state.actor[0].x, dy = item.y - state.actor[0].y;
            range = std::max(range, item.x - startX);
            air |= item.height > 0;
            assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
            // A arma arremessada rebate na parede e passa para tras do jogador.
            unsigned aim =
                16 | ((item.x / 4 - rv_display::layer.x) << 9) | ((item.y / 4 - rv_display::layer.y) << 18);
            assert(call(30, aim | (dx > 36 ? 2 : dx < -36 ? 1 : 0) | (dy > 36 ? 8 : dy < -36 ? 4 : 0)));
        }
        assert(air && !state.loose[0].height && (action == 340 ? range < 400 : range > 400));
        assert(state.pickup == 0 && call(-16) == 257);
        assert(!call(-23, 240));
        assert(call(30, 128) && state.actor[0].weapon == 4 && call(-16) == 0);
        assert(state.gear.hotCount() == 2 && state.gear.item[state.gear.hotSlot(1)] == 4);
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        bool trail = false;
        for (int i = 0; i < 16; ++i) {
            assert(call(30, i % 6 ? 16 : 0));
            for (unsigned j = 0; j < state.missiles; ++j) {
                const auto &trace = state.shots[j];
                assert(trace.width >= 1 && trace.width <= 4);
                trail |= trace.color && (trace.ax != trace.bx || trace.ay != trace.by);
            }
            assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        }
        assert(trail);
        // A coleta devolve a KEK9 a barra. Registre seu ID, equipe pelo
        // inventario e solte de novo. O atalho nao pode puxar a arma do chao.
        auto settle = [&] {
            for (int j = 0; j < 10; ++j)
                assert(call(30));
        };
        assert(call(-18, 10));
        settle();
        assert(state.actor[0].weapon == 32 && call(-18, 10));
        settle();
        assert(state.actor[0].weapon == 4 && call(-18, 10));
        settle();
        assert(state.actor[0].weapon == 32 && touch(150, 280) == 5);
        const auto pistol = state.bar.buttons[1].slot;
        assert(!touch(75 + 160 * (pistol % 3), 137 + 35 * (pistol / 3)));
        settle();
        assert(state.actor[0].weapon == 4 && touch(150, 280) == 5 && !touch(340, 276));
        settle();
        assert(state.looseCount == 1 && state.actor[0].weapon < 0 && call(-18, 10));
        settle();
        assert(state.looseCount == 1 && state.actor[0].weapon == 32);
        printf("KEK9 %s alcance=%d, alvo, coleta e rastro OK\n", action == 340 ? "solta" : "arremessada",
               range);
        assert(call(-8));
    }
    // Os botoes de lancamento passam pelos intents do jogo e devolvem a KEK9.
    auto launch = [&](unsigned x, unsigned y) { return call(-31, x | (y << 9)); };
    for (int id : {36, 37, 38, 39, -1, 28}) {
        assert(call(-1, 512));
        for (int i = 0; i < 4; ++i)
            assert(call(30));
        assert(!launch(127, 94) && !launch(127, 119));
        if (id >= 0)
            state.request = id + 1;
        for (int i = 4; i < 310; ++i) {
            if (i == 40)
                for (int j = 0; j < state.gear.count; ++j)
                    if (state.gear.item[j] == 4)
                        state.request = SelectFirst + j;
            assert(call(30));
        }
        assert(state.actor[0].weapon == 4 && !launch(110, 94) && !launch(128, 182));
        bool grenade = id >= 36;
        auto mask = launch(id == 28 ? 165 : 130, grenade ? 94 : 119);
        assert(mask == (1u << (grenade ? 14 + id - 36 : id == 28 ? 19 : 18)));
        for (int i = 0; i < 10; ++i)
            assert(call(30 | mask));
        if (grenade)
            assert(state.actor[0].weapon == id && state.heldFuse && !launch(130, 94));
        for (int i = 0; i < 5; ++i)
            assert(call(30));
        assert(state.actor[0].weapon == 4 && !state.heldFuse && state.looseCount == (id == 28 ? 2 : 1));
        assert(state.loose[0].item == (grenade ? id : 32));
        if (id == 28)
            assert(state.loose[1].item == 28);
        assert(call(-8));
    }
    assert(call(-1, 512));
    for (int i = 0; i < 310; ++i) {
        if (i == 4 || i == 12)
            state.request = i == 4 ? 37 : 40;
        assert(call(30));
    }
    assert(launch(128, 94) == 16384 && !launch(165, 94) && launch(128, 94) == (1u << 17));
    assert(!launch(165, 94) && launch(128, 94) == 16384);
    assert(call(-8));
    printf("Lancamento rapido de quatro granadas, troca, laminas e retorno a KEK9 OK\n");
    assert(call(-1, 512));
    for (int i = 0; i < 4; i++)
        assert(call(30));
    assert(touch(47, 132) == 1 && touch(290, 106) == 4 && touch(83, 138) == 4);
    for (int i = 4; i < 20; i++)
        assert(call(30));
    assert(touch(453, 106) == 5);
    int grenade = 0;
    while (grenade < state.gear.count && state.gear.item[grenade] != 36)
        ++grenade;
    assert(grenade < state.gear.count && grenade < 12);
    assert(touch(83 + (grenade % 3) * 160, 138 + (grenade / 3) * 35) == 0);
    for (int i = 20; i < 310; i++)
        assert(call(30));
    assert(state.actor[0].weapon == 36);
    int lastFuse = 256;
    for (int i = 0; i < 11; ++i) {
        assert(call(30, 16));
        assert(state.heldFuse > 0 && state.heldFuse < lastFuse && (call(-16) >> 16) == state.heldFuse);
        lastFuse = state.heldFuse;
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
    }
    bool flying = false;
    for (int i = 0; i < 40; ++i) {
        assert(call(30));
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        for (int j = 0; j < state.looseCount; ++j) {
            auto &item = state.loose[j];
            if (item.item == 36) {
                assert(!state.heldFuse && item.fuse && item.fuse < lastFuse);
                lastFuse = item.fuse;
                flying |= item.height > 0;
            }
        }
    }
    assert(flying && lastFuse < 10 && !state.heldFuse && state.actor[0].hp <= 0);
    for (int j = 0; j < state.looseCount; ++j)
        assert(!state.loose[j].fuse);
    printf("Force Grenade comprada, pavio, voo, explosao e queda do equipamento OK\n");
    assert(call(-8));
    assert(call(-1, 0) && call(30, 16));
    assert(call(-9, 33) == 0 && call(-10) == 0);
    assert(touch(47, 132) == 1);
    assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
    assert(rv_display::unchanged(panel));
    // Muda apenas a luz nas margens, sem tocar na camera nem no equipamento.
    state.sight.eye.x ^= 1;
    assert(!rv_display::unchanged(panel));
    state.sight.eye.x ^= 1;
    assert(rv_display::unchanged(panel));
    panel.flags = 3;
    assert(!rv_display::unchanged(panel));
    panel.flags = 1;
    assert(touch(83, 205) == 1);
    assert(call(30 | 256));
    assert(!rv_display::unchanged(panel));
    assert(state.credits == 500 && state.actor[0].weapon == 6 && !state.request);
    assert(touch(453, 106) == 5);
    assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
    assert(touch(86, 277) == 0);
    for (int i = 0; i < 6; i++)
        assert(call(30));
    assert(state.actor[0].weapon == -1);
    assert(touch(150, 280) == 5);
    assert(touch(85, 134) == 0);
    for (int i = 0; i < 6; i++)
        assert(call(30));
    assert(state.gear.equipped >= 0);
    assert(call(-8));
    // Testa o caminho completo do toque ate a segunda mao.
    assert(call(-1, 0) && call(30));
    assert(touch(47, 132) == 1 && touch(83, 205) == 1 && call(30 | 256));
    assert(touch(453, 106) == 5 && touch(154, 275) == 5 && touch(417, 135) == 0);
    for (int i = 0; i < 310; ++i)
        assert(call(30));
    auto &player = state.actor[0];
    assert(player.weapon == 6 && player.offhand == 4);
    int left = player.ammo, right = player.offAmmo;
    for (int i = 0; i < 6; ++i)
        assert(call(30, 1u << 27));
    assert(player.ammo == left && player.offAmmo < right);
    assert(touch(150, 280) == 5 && touch(253, 275) == 0);
    for (int i = 0; i < 5; ++i)
        assert(call(30));
    assert(player.weapon == 4 && player.offhand == 6);
    assert(call(-8));
    // A compra fica no painel. O atalho tem de respeitar a preparacao e a recarga.
    assert(call(-1, 0) && call(30));
    assert(touch(454, 76) == 7 && touch(110, 142) == 7 && call(30));
    assert(state.gear.spell[0].learned && state.credits == 1100);
    assert(touch(458, 75) == 0 && touch(450, 111) == 0 && !state.request);
    for (int i = 0; i < 310; ++i)
        assert(call(30));
    assert(touch(450, 111) == 0 && state.request == CastSpell);
    auto first = rv_display::cursor;
    assert(call(30 | 256));
    assert(state.gear.energy == 70 && state.gear.spell[0].wait);
    assert(rv_display::cursor - first == 5);
    assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
    assert(touch(450, 111) == 0 && !state.request);
    assert(call(-8));
    assert(!call(-7, 5 << 12) && !call(-7, 6 << 9) && !call(-7, 7 << 9));
    assert(call(-32) == 25 && !call(-7, (QuickTest << 12) | 1024));
    for (int map = 0; map < 3; ++map) {
        for (int team = 0; team < 2; ++team) {
            const int opt = (QuickTest << 12) | (team << 2) | map;
            assert(call(-7, opt) && call(-2, reinterpret_cast<uintptr_t>(&panel)) && call(-1, opt));
            for (int i = 0; i < 10; ++i)
                assert(call(30));
            auto &p = state.actor[0];
            assert(state.mode == QuickTest && state.actors == 1 && p.team == team && p.hp == 100);
            assert(state.seconds == 120 && state.critical < 0 && !state.gear.time && !state.gear.freeze);
            assert(p.weapon == (team ? (map == 0 ? 2 : 18) : (map == 2 ? -1 : 2)));
            assert(state.gear.count == (team ? (map == 0 ? 1 : map == 1 ? 3 : 4) : map == 2 ? 0 : 3));
            assert(!touch(48, 131) && !touch(451, 76) && touch(151, 278) == 5);
            assert(call(-2, reinterpret_cast<uintptr_t>(&panel)) && !touch(456, 74));
            assert(call(30, 1u << 31) && call(-2, reinterpret_cast<uintptr_t>(&panel)));
            assert(call(30) && call(-2, reinterpret_cast<uintptr_t>(&panel)));
            if (map == 2 && team) {
                assert(launch(129, 94) == 16384);
                for (int i = 0; i < 60 && p.hp > 0; ++i)
                    assert(call(30 | 16384));
                assert(p.hp <= 0);
                int wait = 0;
                while (p.hp <= 0 && ++wait <= 35)
                    assert(call(30));
                assert(p.hp == 100 && wait >= 29 && wait <= 32 && state.gear.count == 4);
                printf("Teste do editor retorno=%d passos OK\n", wait);
            }
            assert(call(-8));
        }
    }
    assert(call(-1, (QuickTest << 12) | 512 | 2 | (5 << 3)));
    for (int i = 0; i < 8; ++i)
        assert(call(30));
    assert(state.actor[0].weapon == 4 && state.actor[0].ammo == 20);
    for (int i = 0; i < 3610; ++i)
        assert(call(30));
    assert(state.summary && state.result == Result::Final && !state.seconds);
    auto endTick = state.tick;
    assert(call(30, 16) && state.tick == endTick);
    assert(call(-2, reinterpret_cast<uintptr_t>(&panel)) && call(-8));
    for (int gun = 1; gun <= 28; ++gun) {
        assert(call(-1, (QuickTest << 12) | (gun << 3) | (gun % 3) | ((gun % 2) << 2)));
        for (int j = 0; j < 10; ++j)
            assert(call(30));
        assert(state.actor[0].weapon == gun - 1);
        if (gun == 11 || gun == 14) {
            assert(rv_display::energyGun(gun - 1) && !state.actor[0].ammo);
            int energy = state.gear.energy;
            for (int i = 0; i < 40 && state.gear.energy == energy; ++i)
                assert(call(30, 16));
            assert(state.gear.energy < energy);
            printf("Arma %d energia %d -> %d OK\n", gun - 1, energy, state.gear.energy);
        } else
            assert(state.actor[0].ammo > 0);
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)) && call(-8));
    }
    for (int refill : {0, 1}) {
        assert(call(-1, (QuickTest << 12) | (refill << 9) | 5));
        auto run = [&](int n, unsigned keys = 0) {
            while (n--)
                assert(call(30, keys));
        };
        run(40);
        assert(state.actor[0].weapon == 18 && state.actor[0].ammo == 46);
        for (int i = 0; i < 2; ++i) {
            run(70, 16);
            run(5);
            assert(!state.actor[0].ammo);
            run(1, 32);
            run(100);
            assert(state.actor[0].ammo == (refill || !i ? 45 : 0));
            if (!refill && i == 1) {
                // O motor solta a SZTURM quando nao ha mais reservas.
                assert(state.actor[0].weapon == -1 && state.bar.primary == -1);
                assert(state.bar.count == 1 && state.bar.buttons[0].item == 29);
                assert(!call(-18, 1));
            } else {
                assert(state.bar.primary == 1 && !state.bar.depleted && state.bar.buttons[1].item == 18);
            }
        }
        assert(call(-8));
    }
    printf("Teste do editor 28 armas, fim em 120 s e reposicao opcional OK\n");
    assert(!call(-7, (PcDefusal << 12) | 8));
    for (int map = 0; map < 3; ++map) {
        for (int team = 0; team < 2; ++team) {
            const int opt = (PcDefusal << 12) | (team << 2) | map;
            assert(call(-7, opt) && call(-1, opt));
            assert(call(30) && call(30));
            assert(state.mode == Defusal && state.warmup == 15 && !state.gear.freeze);
            assert(state.seconds == (map == 2 ? 100 : 80));
            assert(state.actors == (map == 0 ? 4 : 6));
            assert(state.actor[0].weapon == (team ? 2 : 18));
            assert(call(-8));
        }
    }
    for (int mode = GunFree; mode <= GunTeams; mode++) {
        assert(call(-1, (mode << 12) | 512));
        for (int i = 0; i < 6; i++)
            assert(call(30));
        assert(state.actors == 2 && state.mode == mode && state.warmup == 15);
        assert(touch(455, 73) == 0 && touch(48, 131) == 0);
        assert(touch(250, 279) == 0 && state.request >= SelectFirst);
        for (int i = 0; i < 6; i++)
            assert(call(30));
        assert(state.actor[0].weapon == 29);
        bool swing = false;
        for (int i = 0; i < 22; i++) {
            assert(call(30, 16));
            swing |= state.actor[0].swing >= 5;
            assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        }
        assert(swing);
        assert(touch(250, 279) == 0);
        for (int i = 0; i < 18; i++)
            assert(call(30));
        assert(state.actor[0].weapon == 0);
        assert(call(30, 1u << 31) && call(-2, reinterpret_cast<uintptr_t>(&panel)));
        assert(call(-8));
    }
    for (unsigned size = 1; size <= MaxBots / 2; ++size) {
        assert(call(-1, size << 9));
        for (int i = 0; i < 6; ++i)
            assert(call(30));
        assert(state.actors == 2 * size);
        assert(call(-8));
    }
    // Compara todos os pixels do painel persistente com uma repintura total.
    static uint16_t reference[2 * W * 2 * H];
    CelerScreen full{reference, 2 * W, 2 * W, 2 * H, 0, 3, nullptr, nullptr};
    {
        using namespace rv_display;
        static std::future<void> paint;
        static unsigned forks, refused, recoveries, refusedPairs;
        auto oldIO = videoIO;
        videoIO.forkFrame = [](void *, void (*fn)(void *), void *arg) {
            assert(!paint.valid());
            if (fn == recoverAndPaint)
                ++recoveries;
            if ((fn == paintStripes || fn == recoverAndPaint) && ++forks % 17 == 0) {
                ++refused;
                refusedPairs += fn == recoverAndPaint;
                return 0;
            }
            paint = std::async(std::launch::async, fn, arg);
            return 1;
        };
        videoIO.joinFrame = [](void *) { paint.get(); };
        for (bool pace : {false, true}) {
            forks = refused = recoveries = refusedPairs = 0;
            assert(call(-1, (PcDefusal << 12) | (3 << 9) | 6));
            panel.flags = 3;
            for (int n = 1; n <= 540; ++n) {
                constexpr unsigned directions[] = {1, 4, 2, 8};
                unsigned keys =
                    directions[(n - 1) / 30 % 4] | (n % 90 < 10 ? 16 : 0) | (148 << 9) | (192 << 18);
                const bool pair = pace && n % 5 == 2;
                assert(call(30 | 512 | 2048 | (pair ? 256 : 0), keys));
                std::memset(pixels, 0x5a, sizeof pixels);
                assert(call(-2, reinterpret_cast<uintptr_t>(&panel)) && !paint.valid());
                // A via por linhas le o piso pixel a pixel, sem a paleta de pares.
                fallback(&full);
                assert(!std::memcmp(reference, pixels, sizeof pixels));
                assert(secondStarted == pair);
                n += pair;
                assert(call(-15) && call(-3) == unsigned(n));
            }
            assert(forks == (pace ? 431 : 539) && refused == forks / 17 && call(-8));
            assert(recoveries == (pace ? 108 : 0) && bool(refusedPairs) == pace);
            printf("Cyberaqua 3x3, %u quadros identicos por faixas e linhas, %u recusas e %u duplos OK\n",
                   forks + 1, refused, recoveries);
        }
        videoIO = oldIO;
    }
    auto matchesFull = [&](int mode, int i) {
        using namespace rv_display;
        auto oldPanel = panelCache;
        auto oldHud = hud;
        auto oldShop = previous;
        auto oldBackdrop = backdrop;
        // Simula a descompressao de poses em todos os quadros. A referencia
        // e o painel persistente recebem conteudos iniciais diferentes.
        std::memset(canvas, 0x5a, 8 * sizeof(Pose));
        assert(call(-2, reinterpret_cast<uintptr_t>(&full)));
        if (std::memcmp(reference, pixels, sizeof pixels)) {
            for (int j = 0; j < 4 * W * H; ++j)
                if (reference[j] != pixels[j]) {
                    printf("Divergencia modo=%d passo=%d x=%d y=%d\n", mode, i, (j % (2 * W)) / 2,
                           j / (4 * W));
                    break;
                }
            return false;
        }
        panelCache = oldPanel;
        hud = oldHud;
        previous = oldShop;
        backdrop = oldBackdrop;
        std::memset(canvas, 0xa5, 8 * sizeof(Pose));
        return true;
    };
    // Centraliza a camera de teste nos tanques. O Cosmos continua com os spawns do mapa.
    for (int map : {0, 2, 1}) {
        assert(call(-1, (PcDefusal << 12) | map));
        assert(!sparks::used && !sparks::nstreams);
        assert(call(30) && state.water.count == (map == 0 ? 34u : map == 2 ? 40u : 0u));
        for (int i = 0; map != 1 && i < 96; ++i) {
            assert(call(30));
            state.actor[0].x = map == 0 ? 3328 : 5064;
            state.actor[0].y = map == 0 ? (i < 48 ? 544 : 2528) : 3712;
            panel.flags = i ? 1 : 3;
            assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
            assert(matchesFull(map, i));
            if (i == 36 || i == 85) {
                const auto count = sparks::used;
                unsigned small = 0, large = 0;
                for (unsigned j = 0; j < count; ++j) {
                    auto clip = sparks::patterns[sparks::dots[j].pattern].clip;
                    small += clip && clip <= 4;
                    large += clip == 5 || clip == 6;
                }
                assert(small && large);
                sparks::used = 0;
                assert(call(-2, reinterpret_cast<uintptr_t>(&full)));
                assert(std::memcmp(reference, pixels, sizeof pixels));
                sparks::used = count;
                auto seed = sparks::seed;
                auto ticks = updates;
                assert(call(30, 1u << 31));
                assert(sparks::used == count && sparks::seed == seed && updates == ticks);
                printf("Bolhas no mapa %d, pequenas=%u grandes=%u, pausa OK\n", map, small, large);
            }
            if (i == 95) {
                state.water.count = 0;
                assert(call(-2, reinterpret_cast<uintptr_t>(&full)));
                assert(std::memcmp(reference, pixels, sizeof pixels));
            }
        }
        assert(call(-8));
    }
    printf("Aquarios em 192 quadros persistentes e limpeza em Silo OK\n");
    // Silo nao tem bolhas. Isola os efeitos de disparo, fumaca e contato.
    assert(call(-1, (PcDefusal << 12) | 1 | (3 << 9)));
    int visibleShots = 0, peakEvents = 0, peakParticles = 0;
    unsigned litFrames = 0, visibleLights = 0, peakEdges = 0, peakLights = 0;
    unsigned totalSmoke = 0, totalParticles = 0;
    for (int i = 0; i < 270; ++i) {
        assert(call(30 | 2048, 16 | (420 << 9) | (256 << 18)));
        assert(state.particles.count < 32 && sparks::used < std::size(sparks::dots));
        unsigned smoke = 0;
        for (unsigned j = 0; j < sparks::used; ++j)
            smoke += sparks::patterns[sparks::dots[j].pattern].smoke;
        assert(smoke == sparks::smokeCount && smoke <= 120);
        totalSmoke += smoke;
        totalParticles += sparks::used;
        peakEvents = std::max(peakEvents, int(state.particles.count));
        peakParticles = std::max(peakParticles, int(sparks::used));
        panel.flags = i ? 1 : 3;
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)) && matchesFull(1, i));
        assert(!state.lights.overflow);
        if (const unsigned n = state.lights.count) {
            ++litFrames;
            peakLights = std::max(peakLights, n);
            unsigned edges = 0;
            for (unsigned j = 0; j < n; ++j) {
                const auto &l = state.lights.data[j];
                assert(l.radius >= 4 && l.end > edges && l.end <= MaxSight && l.core > 0.f);
                edges = l.end;
            }
            peakEdges = std::max(peakEdges, edges);
            state.lights.count = 0;
            assert(call(-2, reinterpret_cast<uintptr_t>(&full)));
            visibleLights += std::memcmp(reference, pixels, sizeof pixels) != 0;
            state.lights.count = n;
        }
        if (sparks::used) {
            unsigned count = sparks::used;
            sparks::used = 0;
            assert(call(-2, reinterpret_cast<uintptr_t>(&full)));
            visibleShots += std::memcmp(reference, pixels, sizeof pixels) != 0;
            sparks::used = count;
        }
    }
    assert(visibleShots >= 240 && peakEvents && peakParticles && totalSmoke && call(-8));
    printf("Silo luz em %u quadros, visivel em %u, pico de %u luzes e %u arestas\n",
           litFrames, visibleLights, peakLights, peakEdges);
    assert(visibleLights >= 30);
    printf("Silo 270 quadros, particulas acumuladas=%u fumaca=%u\n", totalParticles, totalSmoke);
    printf("Silo efeitos visiveis em %d de 270 quadros, pico de %d eventos e %d particulas\n",
           visibleShots, peakEvents, peakParticles);
    int reused = 0;
    int compared = 0;
    for (int mode = Defusal; mode <= PcDefusal; mode++) {
        assert(call(-1, (mode << 12) | (mode % 3) | 256));
        for (int i = 0; i < (mode == PcDefusal ? 1020 : 720); i++) {
            ++compared;
            unsigned keys = (i % 90 > 80 ? 2 : 0) | (i % 21 < 9 ? 16 : 0) | (i % 53 == 0 ? 32 : 0);
            if (i % 154 >= 149)
                keys = 1u << 31;
            if (i == 200)
                touch(156, 280);
            if (i == 204)
                touch(456, 76);
            int cmd = 25 + i / 180;
            if (i % 85 < 4)
                cmd |= 1 << 20;
            if (i % 120 < 18)
                cmd |= 8192;
            if (i % 90 == 87)
                cmd |= 4096;
            assert(call(cmd, keys));
            if (i % 64 == 0)
                panel.flags = 3;
            else
                panel.flags = 1;
            call(-9, 33);
            assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
            using namespace rv_display;
            for (auto bits : ControlCache::retained.tiles)
                reused += __builtin_popcount(bits);
            if (!matchesFull(mode, i))
                return 1;
        }
        assert(call(-8));
    }
    assert(reused > 10000);
    printf("%d quadros identicos, blocos preservados=%d\n", compared, reused);
    // A base de Metropolis em Cyberaqua tem linhas da area de bomba e objetos
    // sob varios controles. Compare uma sequencia persistente com o quadro cheio.
    assert(call(-1, (PcDefusal << 12) | (5 << 9) | 4 | 2));
    panel.flags = 1;
    unsigned kept = 0;
    for (int i = 0; i < 900; ++i) {
        using namespace rv_display;
        if (i == 180 || i == 720)
            assert(touch(156, 280) == 5);
        if (i == 186 || i == 724)
            assert(touch(456, 76) == 0);
        assert(call(23 + i % 8));
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        for (auto bits : background)
            kept += __builtin_popcount(bits);
        if (!matchesFull(PcDefusal, i))
            return 1;
    }
    assert(kept && call(-8));
    printf("Cyberaqua 5x5, 900 quadros identicos, blocos de fundo=%u\n", kept);
    // O aquecimento de Minilab acumula itens no piso e move varias caixas
    // ao mesmo tempo. A primeira rodada inclui a troca da camera.
    assert(call(-1, (PcDefusal << 12) | (5 << 9) | 4));
    unsigned localChanges = 0, itemsOnFloor = 0;
    for (int i = 0; i < 1800; ++i) {
        using namespace rv_display;
        assert(call(30));
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        itemsOnFloor = std::max(itemsOnFloor, backdrop.items);
        unsigned dirty = 0, retained = 0;
        for (int j = 0; j < Bands; ++j) {
            dirty |= changedDecor[j];
            retained |= ControlCache::retained.tiles[j];
        }
        localChanges += dirty && retained;
        if (!matchesFull(PcDefusal, i))
            return 1;
    }
    assert(itemsOnFloor && localChanges && call(-8));
    printf("Minilab 1800 quadros identicos, itens=%u mudancas com controles preservados=%u\n", itemsOnFloor,
           localChanges);
    // Objetos sobrepostos na borda, sob os botoes e na area de jogo.
    // A comparacao tambem cobre sombra, rotacao, coleta e fim de queda.
    assert(call(-1, (PcDefusal << 12) | (5 << 9) | 4) && call(30));
    assert(state.moving >= 2);
    for (int i = 0; i < 96; ++i) {
        using namespace rv_display;
        constexpr int points[][2] = {{-3, 5}, {50, 229}, {461, 216}, {250, 170}, {499, 55}, {508, 298}};
        const auto &pos = points[i / 16];
        const int k = i % 16;
        const auto x = int16_t(4 * (layer.x + pos[0]));
        const auto y = int16_t(4 * (layer.y + pos[1]));
        state.moving = k == 15 ? 0 : k < 12 ? 2 : 1;
        for (int j = 0; j < 2; ++j) {
            auto &m = state.bodies[j];
            m.x = x + 8 * j;
            m.y = y + (k > 6 ? 28 : 0);
            m.ux = k < 5 ? 1024 : 0;
            m.uy = k < 5 ? 0 : 1024;
        }
        if (k == 9)
            std::swap(state.bodies[0], state.bodies[1]);
        state.looseCount = k < 2 || k >= 14 ? 0 : k == 13 ? 1 : 2;
        state.loose[0] = {x, y, 127, 0, 1, 64, uint8_t(k < 4 ? 10 : 0), 0};
        state.loose[1] = {x, y, 0, 127, 2, 48, 0, uint8_t(k == 11 ? 20 : 0)};
        if (k == 8)
            std::swap(state.loose[0], state.loose[1]);
        state.pickup = k >= 5 && k <= 7 ? 0 : -1;
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        if (!matchesFull(PcDefusal, 1800 + i))
            return 1;
    }
    assert(call(-8));
    printf("Objetos junto aos controles e bordas, 96 quadros identicos\n");
    // Repete o quadro sem movimentar a camera. O placar cobre o historico
    // e deve invalidar os blocos mesmo se nenhuma eliminacao nova ocorrer.
    assert(call(-1, 1 << 9) && call(30));
    auto &history = state.recent;
    history.count = feed::Limit;
    for (int j = 0; j < int(feed::Limit); ++j) {
        auto &k = history.entries[j];
        k.killer = {"RESISTANCE", feed::Participant::Local};
        k.victim = {"METROPOLIS", feed::Participant::Metro};
        k.assist = {"ASSISTENTE", 0};
        k.tool = j == 0 ? -1 : j == 1 ? feed::SpellBase : j == 2 ? BombId : j;
        k.flags = j == 0 ? feed::Entry::Suicide : feed::Entry::Headshot | feed::Entry::Wallbang;
    }
    for (int i = 0; i < 13; ++i) {
        showScores = i == 4;
        if (i == 7)
            history.entries[3].tool = 32;
        if (i == 9)
            history.count = 1;
        if (i == 11)
            history.count = 0;
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        if (!matchesFull(Defusal, i))
            return 1;
    }
    assert(call(-8));
    printf("Historico com cinco linhas, placar, troca de arma e expiracao OK\n");
    assert(call(-1, (GunFree << 12) | (5 << 9) | 256 | 2));
    unsigned deadFrames = 0, restored = 0, saved = 0;
    for (int i = 0; i < 720; ++i) {
        assert(call(21));
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        if (state.actor[0].hp <= 0) {
            ++deadFrames;
            for (auto bits : rv_display::ControlCache::retained.tiles)
                saved += __builtin_popcount(bits);
        } else if (before[0].hp <= 0 && deadFrames)
            ++restored;
        if (!matchesFull(GunFree, i))
            return 1;
    }
    assert(deadFrames && restored && saved);
    printf("Cyberaqua Solo, 720 quadros, %u eliminados, %u retornos e %u blocos preservados\n", deadFrames,
           restored, saved);
    // Sem tela, o segundo passo ainda precisa rodar na barreira.
    assert(call(512 | 256) && call(-15) && call(-3) == 722);
    assert(call(512 | 256) && call(-2, reinterpret_cast<uintptr_t>(&panel)));
    assert(secondStarted && pendingStep.valid());
    assert(call(-8) && !pendingStep.valid() && !secondStarted);
    // Sem som, repintar a tela nao pode consumir o resultado nem pedir outro passo.
    assert(call(-1, (PcDefusal << 12) | (3 << 9) | 6));
    assert(call(30) && call(256 | 30, 1));
    const auto twoSteps = state;
    assert(call(-8));
    assert(call(-1, (PcDefusal << 12) | (3 << 9) | 6));
    assert(call(30));
    const auto initial = state;
    assert(call(512 | 256 | 30, 1));
    for (int i = 0; i < 2; ++i) {
        assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
        assert(secondStarted && pendingStep.valid());
        assert(!std::memcmp(&initial, &state, sizeof state));
    }
    assert(call(-15) && call(-3) == 3 && !secondStarted && !pendingStep.valid());
    assert(!std::memcmp(&twoSteps, &state, sizeof state));
    assert(call(-8));
    printf("Recuperacao sem som, duas apresentacoes e dois passos em ordem OK\n");
    // Minilab, Metropolis. O espectador segue a posicao e a visao do alvo,
    // mas o jogador local conserva o primeiro lugar na lista de atores.
    assert(call(-1, (PcDefusal << 12) | (5 << 9) | 4));
    unsigned watched = 0, hidden = 0, returns = 0, cameraFrames = 0;
    for (int i = 0; i < 3700; ++i) {
        auto prev = state.camera;
        unsigned keys = state.actor[0].hp > 0 ? 69 : 0;
        if (prev.acceptsInput && i % 30 == 1)
            keys = 16;
        if (prev.acceptsInput && i % 30 == 15)
            keys = 1u << 27;
        assert(call(30, keys));
        const unsigned target = state.camera.index;
        assert((call(-30) & 255) == target && !std::strcmp(state.actor[0].name, "S31"));
        if (target || prev.index || state.camera.acceptsInput) {
            assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
            const auto &who = state.actor[target];
            assert(rv_display::layer.x ==
                   std::clamp(who.x / 4 - W / 2, 0, storage->data.level.width / 4 - W));
            assert(rv_display::layer.y ==
                   std::clamp(who.y / 4 - H / 2, 0, storage->data.level.height / 4 - H));
            if (!matchesFull(PcDefusal, i))
                return 1;
            ++cameraFrames;
            if (target)
                state.camera.hideDetails ? ++hidden : ++watched;
            if (prev.index && state.actor[0].hp > 0)
                ++returns;
        }
    }
    printf("Camera %u telas, aliado=%u rival=%u retornos=%u\n", cameraFrames, watched, hidden, returns);
    assert(watched && hidden && returns && call(-8));
    for (int mode = Defusal; mode <= GunTeams; ++mode) {
        assert(call(-1, (mode << 12) | (5 << 9) | mode));
        assert(call(512));
        unsigned steps = 1;
        for (int i = 0; i < 120; ++i) {
            bool recovery = i % 5 == 1;
            auto snapshot = state;
            assert(call(512 | (recovery ? 256 : 0), i % 2 ? 2 : 16));
            assert(pendingStep.valid() && !call(512));
            assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
            assert(!std::memcmp(&state, &snapshot, sizeof state));
            assert(call(-15) && !pendingStep.valid());
            steps += recovery ? 2 : 1;
            assert(call(-3) == steps);
            if (i > 5)
                assert(state.actors == MaxBots);
            if (i == 60) {
                assert(call(512, 1u << 31) && !pendingStep.valid());
                assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
                assert(call(-15) && call(-3) == steps);
            }
        }
        assert(call(512) && pendingStep.valid());
        assert(call(-8) && !pendingStep.valid());
    }
    printf("360 quadros paralelos OK, pausa, recuperacao e saida durante o passo\n");
    // Mesmo quadro visivel e mesmos intervalos de PCM. Na referencia, a mistura
    // precede o passo. No app ela ocorre durante o passo da outra CPU.
    std::vector<uint8_t> pcm;
    std::vector<muzzle::Snapshot> snapshots;
    unsigned events = 0, referenceReads = 0;
    for (bool parallel : {false, true}) {
        assert(call(-1, (GunTeams << 12) | (5 << 9) | 256 | 2));
        if (!parallel)
            mixer::bank.reset(nullptr, 0);
        reads = 0;
        mixer::clockTick = 0;
        for (unsigned j = 0; j < mixer::ClipCount; ++j)
            mixer::cached(j) = {};
        assert(call(30));
        size_t cursor = 0;
        unsigned elapsed = 0;
        for (int i = 0; i < 540; ++i) {
            if (i == 227) {
                assert(call(30, 1u << 31) && !call(-9, 33));
                elapsed = 0;
                assert(call(30));
            }
            unsigned cmd = 30 | (i % 12 == 4 ? 256 : 0);
            unsigned key = (i % 80 < 20 ? 16 : 2);
            if (parallel)
                assert(call(cmd | 512, key) && pendingStep.valid());
            unsigned ms = i % 12 == 5 ? 97 : 33;
            unsigned samples = (elapsed + ms) * 441 / 10 - elapsed * 441 / 10;
            elapsed += ms;
            if (!parallel) {
                // Referencia escalar. Mistura o intervalo inteiro, sem cortar em 60 ms.
                for (unsigned k = 0; k < samples; ++k) {
                    int sum = 0;
                    for (auto &v : mixer::voices)
                        if (v.clip) {
                            int x = v.clip->data[v.pos / 384];
                            sum += x * std::abs(x) * v.gain;
                            v.pos += v.pitch;
                            if (v.pos >= v.clip->size * 384)
                                v = {};
                        }
                    auto sample = uint16_t(std::clamp(sum / 192, -32768, 32767));
                    pcm.push_back(uint8_t(sample));
                    pcm.push_back(uint8_t(sample >> 8));
                }
            } else {
                size_t start = cursor;
                while (ms) {
                    unsigned chunk = std::min(ms, 60u);
                    unsigned n = call(-9, chunk);
                    assert(n && n <= AudioSpace && cursor + n <= pcm.size());
                    assert(!std::memcmp(work, pcm.data() + cursor, n));
                    cursor += n;
                    ms -= chunk;
                }
                assert(cursor - start == 2 * samples);
                auto visible = state;
                assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
                assert(secondStarted == bool(cmd & 256));
                if (secondStarted)
                    assert(call(-2, reinterpret_cast<uintptr_t>(&panel)));
                assert(!std::memcmp(&visible, &state, sizeof state));
            }
            assert(parallel ? call(-15) : call(cmd, key));
            if (!parallel)
                snapshots.push_back(state);
            else
                assert(!std::memcmp(&state, &snapshots[i], sizeof state));
        }
        if (!parallel) {
            referenceReads = reads;
            events = call(-10);
        } else {
            assert(reads < referenceReads);
            printf("540 quadros iguais, leituras de poses e sons %u para %u\n", referenceReads, reads);
        }
        assert((!parallel || cursor == pcm.size()) && events && call(-10) == events);
        for (unsigned j = 0; j < mixer::ClipCount; ++j)
            assert(mixer::cached(j).size && mixer::cached(j).last);
        assert(call(512) && pendingStep.valid() && call(-22));
        assert(!call(-9, 33) && call(-15) && !call(-9, 33));
        assert(call(-10) == events && call(-8));
    }
    assert(std::any_of(pcm.begin(), pcm.end(), [](uint8_t b) { return b != 0; }));
    printf("PCM paralelo identico em %zu bytes, %u sons, pausa e falha de saida OK\n", pcm.size(), events);
    // A capacidade depende do piso. Verifique tambem os mapas com menos
    // espaco e as trocas de mapa sem descarregar o modulo.
    for (unsigned map = 0; map < 3; ++map) {
        pcm.clear();
        for (bool cached : {false, true}) {
            assert(call(-1, (GunFree << 12) | (5 << 9) | 256 | map));
            if (!cached)
                mixer::bank.reset(nullptr, 0);
            for (unsigned j = 0; j < mixer::ClipCount; ++j)
                mixer::cached(j) = {};
            audioReads = mixer::clockTick = 0;
            size_t offset = 0;
            for (unsigned step = 0; step < 2400; ++step) {
                assert(call(30));
                unsigned n = call(-9, 33);
                assert(n && n <= AudioSpace);
                if (!cached)
                    pcm.insert(pcm.end(), work, work + n);
                else
                    assert(offset + n <= pcm.size() && !std::memcmp(work, pcm.data() + offset, n));
                offset += n;
            }
            if (!cached)
                referenceReads = audioReads;
            else {
                assert(offset == pcm.size());
                assert(map ? audioReads < referenceReads : audioReads == referenceReads);
                printf("Mapa %u, 2400 passos, %zu bytes PCM iguais, SD %u para %u\n", map, offset,
                       referenceReads, audioReads);
            }
            assert(call(-8));
        }
    }
    printf("Toques OK, duas armas, inversao, magia e cinco ondas de choque\n");
}
