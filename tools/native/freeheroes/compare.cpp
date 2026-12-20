// Prova diferencial opcional: usa a implementacao C++20 do FreeHeroes no host.
#include <cassert>
#include <cstdio>
#include <tuple>
#include "core/Field.hpp"
#define FreeHeroes Reference
#include "BattleField.cpp"
#include "BattleFieldPathFinder.cpp"
#undef FreeHeroes
int main() {
    namespace fh = FreeHeroes::Core;
    namespace ref = Reference::Core;
    ref::BattleFieldGeometry geometry{fh::width, fh::height};
    int cases = 0;
    for (int layout = 0; layout < 4; layout++)
        for (int i = 0; i < fh::cells; i++) {
            ref::BattleFieldPathFinder original(geometry);
            ref::BattlePositionSet obstacles;
            fh::BattleFieldPathFinder port;
            bool blocked[fh::cells] = {};
            for (int k = 0; k < fh::cells; k++) {
                if (i == k || !layout || (k * 17 + i * 5) % 13 >= layout)
                    continue;
                blocked[k] = true;
                obstacles.insert({k % fh::width, k / fh::width});
            }
            const fh::BattlePosition start{i % fh::width, i / fh::width};
            original.setObstacles(obstacles);
            original.floodFill({start.x, start.y});
            port.floodFill(start, blocked);
            for (int j = 0; j < fh::cells; j++) {
                if (i == j)
                    continue;
                ref::BattlePosition end{j % fh::width, j / fh::width};
                fh::BattlePosition p{end.x, end.y};
                assert(original.distanceTo(end) == port.distanceTo(p));
                auto path = original.fromStartTo(end);
                assert((int)path.size() == std::max(0, port.distanceTo(p)));
                int step = 0;
                for (auto node : path) {
                    auto q = port.fromStartTo(p, ++step);
                    assert(q.x == node.x && q.y == node.y);
                }
                cases++;
            }
        }
    printf("%d rotas conferidas com FreeHeroes\n", cases);
}
