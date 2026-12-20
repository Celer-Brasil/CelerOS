// O equipamento inicial e personalizado so neste executavel de teste.
// O modo original decide o que cabe e solta os objetos excedentes.
#include "service.cpp"
#include "lz4/lz4.h"
#include <fstream>
#undef NDEBUG
#include <cassert>

static Atlas atlas;
int main(int argc, char **argv) {
    assert(argc == 2);
    std::ifstream file(std::string(argv[1]) + "/v08_de_cyberaqua.hc", std::ios::binary);
    std::vector<char> data((std::istreambuf_iterator<char>(file)), {});
    assert(LZ4_decompress_safe(data.data(), reinterpret_cast<char *>(&atlas), data.size(), sizeof atlas) ==
           sizeof atlas);
    auto &level = atlas.level;
    level.team = 1;
    level.mode = PcDefusal;
    level.seconds = 100;
    level.quota = 2;
    int token = 0;
    assert(hyper_call(&token, 1, &level));
    auto &eq = active->rules.factions[faction_type::METROPOLIS].warmup_initial_eq;
    eq.num_given_ammo_pieces = 1;
    eq.other_equipment.clear();
    eq.other_equipment.push_back({20, active->equipment.items[36]});
    eq.other_equipment.push_back({1, active->equipment.items[37]});
    belt::Snapshot s{};
    auto step = [&](unsigned request) {
        s.request = request;
        for (int i = 0; i < 8; ++i)
            assert(hyper_call(&token, belt::Step, &s));
    };
    step(0);
    auto &b = s.bar;
    assert(s.gear.count == MaxCarry && b.count == 4);
    assert(b.buttons[0].item == 33 && b.buttons[0].slot >= MaxCarry);
    assert(b.buttons[2].item == 36 && b.buttons[2].copies > MaxCarry);
    assert(b.buttons[3].item == 37 && b.buttons[3].slot >= MaxCarry);
    const unsigned original = b.buttons[0].slot, stack = b.buttons[2].copies;
    backpack::Page page{};
    page.offset = original / backpack::Cells * backpack::Cells;
    assert(hyper_call(&token, backpack::Read, &page) == backpack::Version);
    assert(page.rows[original - page.offset].item == 33);
    step(SwapHot + 2);
    assert(b.buttons[0].item == 36 && b.buttons[2].item == 33);
    step(belt::Select + 2);
    assert(s.actor[0].weapon == 33 && b.primary == 2);
    step(PairHot);
    assert(s.actor[0].weapon == 36 && s.actor[0].offhand == 36);
    assert(b.primary == 0 && b.secondary == 0 && b.buttons[0].copies == stack);
    step(belt::Select + 3);
    assert(s.actor[0].weapon == 37 && b.primary == 3);
    hyper_call(&token, -1, nullptr);
    printf("Barra PC, item %u, pilha de %u, troca e duas maos OK\n", original + 1, stack);
}
