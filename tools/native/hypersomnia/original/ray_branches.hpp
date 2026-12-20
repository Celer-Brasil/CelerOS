#pragma once
#include "ray_index.hpp"
#include <Box2D/Collision/b2DynamicTree.h>
#include <Box2D/Dynamics/b2Fixture.h>
#ifdef HYPER_VALIDATE_INDEX
#include <cstdlib>
#endif

namespace ray_index {
// Um canal para cada categoryBits frequente, consulta (1) e projetil (64).
// Para os demais valores ou grupos de colisao, manter o algoritmo original.
constexpr uint16_t Query = 1, Bullet = 64;
// Mascaras mais frequentes em Minilab. O atalho so vale para a mascara
// exata e groupIndex zero. O restante continua pelo indice de categorias.
constexpr uint16_t SightMask = 2, ShotMask = 1955;
using Links = int16_t[Batch::Limit];
inline Links sight, shots;
struct Branches {
    const uint16_t *categories;
    uint16_t mask;
    const int16_t *links;
};

inline int16_t combine(int parent, int16_t left, int16_t right) {
    return left < 0 ? right : right < 0 ? left : parent;
}

// A caixa da folha esta contida nas dos pais. O teste de eixo separador
// usa float e pode arredondar de forma diferente em cada caixa. Antes
// de aceitar a folha, reaplique o teste original nos pais pulados. Ele
// independe da fracao do raio atualizada por impactos anteriores.
inline bool passesParents(const b2TreeNode *nodes, const int16_t *links, int i, b2Vec2 p1, b2Vec2 v,
                          b2Vec2 abs_v) {
    while ((i = nodes[i].parent) != b2_nullNode) {
        if (links[i] == i)
            continue;
        const auto &box = nodes[i].aabb;
        if (b2Abs(b2Dot(v, p1 - box.GetCenter())) - b2Dot(abs_v, box.GetExtents()) > 0.0f)
            return false;
    }
    return true;
}

// Percurso em pos-ordem pelos pais, sem recursao nem pilha adicional.
// A uniao das categorias de cada filho e conservadora. A decisao final
// continua no ShouldRaycast original, inclusive a exclusao do emissor.
inline void build(const b2TreeNode *nodes, int root) {
    auto &vision = batch.categories[0];
    auto &bullets = batch.categories[1];
    int i = root;
    for (;;) {
        while (!nodes[i].IsLeaf())
            i = nodes[i].child1;
        const auto &filter = static_cast<const b2FixtureProxy *>(nodes[i].userData)->fixture->GetFilterData();
        vision[i] = filter.maskBits & Query ? filter.categoryBits : 0;
        bullets[i] = filter.maskBits & Bullet ? filter.categoryBits : 0;
        sight[i] = vision[i] & SightMask ? i : -1;
        shots[i] = bullets[i] & ShotMask ? i : -1;
        for (;;) {
            if (i == root)
                return;
            const int parent = nodes[i].parent;
            const int left = nodes[parent].child1, right = nodes[parent].child2;
            if (i == left) {
                i = right;
                break;
            }
            vision[parent] = vision[left] | vision[right];
            bullets[parent] = bullets[left] | bullets[right];
            sight[parent] = combine(parent, sight[left], sight[right]);
            shots[parent] = combine(parent, shots[left], shots[right]);
            i = parent;
        }
    }
}

inline Branches lookup(const void *callback, const b2TreeNode *nodes, int root, int capacity) {
    if (callback != request.callback || !request.filter || capacity > Batch::Limit)
        return {};
    const auto &filter = *request.filter;
    if (filter.groupIndex || (filter.categoryBits != Query && filter.categoryBits != Bullet))
        return {};
    if (nodes != batch.tree) {
        batch.tree = nodes;
        batch.count = 0;
    }
    // A montagem nao compensa em consultas isoladas.
    if (batch.count < 8) {
        if (++batch.count < 8)
            return {};
        build(nodes, root);
    }
    const bool bullet = filter.categoryBits == Bullet;
    const auto *links =
        filter.maskBits == (bullet ? ShotMask : SightMask) ? (bullet ? shots : sight) : nullptr;
    return {batch.categories[bullet], filter.maskBits, links};
}

#ifdef HYPER_VALIDATE_INDEX
inline unsigned skipped[2]{};

// No host, demonstre para cada ramo podado que nenhuma folha poderia
// passar pelo filtro. A checagem usa o predicado do proprio Box2D.
inline void check(const b2TreeNode *nodes, int i) {
    const auto &n = nodes[i];
    if (n.IsLeaf()) {
        const auto fixture = static_cast<const b2FixtureProxy *>(n.userData)->fixture;
        if (b2ContactFilter::ShouldCollide(request.filter, &fixture->GetFilterData()))
            std::abort();
    } else {
        check(nodes, n.child1);
        check(nodes, n.child2);
    }
}

inline void checkJump(const b2TreeNode *nodes, int start, int end) {
    while (end != start) {
        ++skipped[request.filter->categoryBits == Bullet];
        const int p = nodes[end].parent;
        if (p == b2_nullNode)
            std::abort();
        check(nodes, nodes[p].child1 == end ? nodes[p].child2 : nodes[p].child1);
        end = p;
    }
}
#endif
} // namespace ray_index
