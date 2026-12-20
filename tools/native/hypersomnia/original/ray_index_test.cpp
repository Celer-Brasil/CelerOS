// Compara a ordem e a geometria dos impactos com e sem o indice no mesmo mundo.
#include <Box2D/Dynamics/b2World.h>
#include <Box2D/Dynamics/b2Body.h>
#include <Box2D/Dynamics/b2Fixture.h>
#include <Box2D/Collision/Shapes/b2PolygonShape.h>
#include "ray_branches.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <thread>
#include <tuple>
#include <vector>

struct Cast final : b2RayCastCallback {
    b2Filter filter;
    bool clip;
    unsigned calls = 0;
    std::vector<b2Fixture *> candidates;
    std::vector<std::tuple<b2Fixture *, float, float, float, float, float>> hits;
    bool ShouldRaycast(b2Fixture *f) override {
        ++calls;
        if (!b2ContactFilter::ShouldCollide(&filter, &f->GetFilterData()))
            return false;
        candidates.push_back(f);
        return true;
    }
    float ReportFixture(b2Fixture *f, const b2Vec2 &point, const b2Vec2 &normal, float fraction) override {
        hits.emplace_back(f, point.x, point.y, normal.x, normal.y, fraction);
        return clip ? fraction : 1.f;
    }
};

static b2Fixture *add(b2World &world, int x, int y, uint16_t category) {
    b2BodyDef body;
    body.transform.p.Set(x, y);
    b2PolygonShape box;
    box.SetAsBox(.25f, .25f);
    b2FixtureDef fixture;
    fixture.shape = &box;
    fixture.filter.categoryBits = category;
    return world.CreateBody(&body)->CreateFixture(&fixture);
}

static unsigned checks;
static void pairOfRays(b2World &world, b2Filter filter, b2Vec2 begin, b2Vec2 end, bool clip,
                       int expectedPruning = -1) {
    Cast reference, indexed;
    reference.filter = indexed.filter = filter;
    reference.clip = indexed.clip = clip;
    world.RayCast(&reference, begin, end);
    {
        ray_index::Scope scope(&indexed, filter);
        world.RayCast(&indexed, begin, end);
    }
    assert(reference.candidates == indexed.candidates);
    assert(reference.hits == indexed.hits);
    if (expectedPruning >= 0) {
        assert(reference.calls > 0);
        assert(expectedPruning ? indexed.calls < reference.calls : indexed.calls == reference.calls);
    }
    ++checks;
}

static void compare(b2World &world, b2Filter filter, bool prune, float y = 0, bool reverse = false) {
    const b2Vec2 begin(reverse ? 40 : -1, y), end(reverse ? -1 : 40, y);
    for (int i = 0; i < 20; ++i)
        pairOfRays(world, filter, begin, end, i % 2, i == 18 ? int(prune) : -1);
}

static void diagonals() {
    b2World world({0, 0});
    for (int i = 0; i < 391; ++i)
        add(world, i % 23, i / 23, i % 19 == 0 ? 2 : i % 7 == 0 ? 1024 : 4);
    // As duas mascaras usam a mesma arvore. A linha sempre passa pelo
    // centro ou pelo canto de uma caixa, inclusive com componentes nulas.
    for (int i = 0; i < 4096; ++i) {
        const int id = (i * 19) % 391;
        const b2Vec2 p(id % 23 + (i & 1 ? .25f : 0.f), id / 23 + (i & 2 ? -.25f : 0.f));
        b2Vec2 d((i * 37) % 61 - 30, (i * 53) % 59 - 29);
        if (!d.x && !d.y)
            d.x = 30;
        b2Filter f;
        f.categoryBits = i & 4 ? 1 : 64;
        f.maskBits = i & 4 ? 2 : 1955;
        pairOfRays(world, f, p - d, p + d, i & 8);
    }
}

int main() {
    diagonals();
#ifdef HYPER_VALIDATE_INDEX
    // Se faltar a especializacao, os impactos ainda coincidem. Exija que
    // o ensaio tenha usado atalhos nos dois canais.
    assert(ray_index::skipped[0] && ray_index::skipped[1]);
    std::printf("Nos pulados nas diagonais, visao=%u tiros=%u\n", ray_index::skipped[0],
                ray_index::skipped[1]);
#endif
    b2World world({0, 0});
    auto *target = add(world, 0, 0, 4);
    for (int i = 1; i < 32; ++i)
        add(world, i, 0, i % 5 ? 4 : 2);
    b2Filter filter;
    filter.maskBits = 2;
    compare(world, filter, true);
    // A caixa tem meia altura de 0,25. Inclua os dois floats vizinhos
    // a cada borda, nos dois sentidos e com ou sem encurtamento do raio.
    for (bool bullet : {false, true}) {
        b2Filter edge;
        edge.categoryBits = bullet ? 64 : 1;
        edge.maskBits = bullet ? 1955 : 2;
        for (float limit : {-.25f, .25f})
            for (float y : {std::nextafter(limit, -1.f), limit, std::nextafter(limit, 1.f)})
                for (bool reverse : {false, true})
                    compare(world, edge, true, y, reverse);
    }
    auto changed = target->GetFilterData();
    changed.categoryBits = 2;
    changed.maskBits = 1;
    // A barreira da arena pode transferir a simulacao entre threads.
    std::thread([&] { target->SetFilterData(changed); }).join();
    compare(world, filter, true);
    filter.categoryBits = 64;
    compare(world, filter, true);
    changed.maskBits = 64;
    target->SetFilterData(changed);
    compare(world, filter, true);
    target->GetBody()->SetTransform({17, 3}, .3f);
    compare(world, filter, true);
    world.DestroyBody(target->GetBody());
    compare(world, filter, true);
    auto *replacement = add(world, 0, 0, 4);
    compare(world, filter, true);
    filter.groupIndex = 2;
    changed.groupIndex = 2;
    changed.categoryBits = 4;
    replacement->SetFilterData(changed);
    compare(world, filter, false);
    filter.groupIndex = 0;
    filter.categoryBits = 65;
    compare(world, filter, false);
    filter.categoryBits = 1;
    {
        b2World second({0, 0});
        add(second, 0, 0, 4);
        compare(second, filter, true);
    }
    compare(world, filter, true);
    for (int i = 0; i < 512; ++i)
        add(world, i, 10, 4);
    compare(world, filter, false);
    std::printf("Raios %u pares com impactos identicos e poda conferida\n", checks);
}
