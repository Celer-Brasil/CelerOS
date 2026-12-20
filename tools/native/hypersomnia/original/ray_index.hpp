#pragma once
#include <Box2D/Dynamics/b2Filter.h>

// A arena serializa o Box2D pela barreira do worker. No host um passo
// pode ocorrer em outra thread e deve invalidar o mesmo indice.
namespace ray_index {
struct Request {
    const void *callback;
    const b2Filter *filter;
};
struct Batch {
    static constexpr int Limit = 1024;
    const void *tree;
    unsigned count;
    uint16_t categories[2][Limit];
};
inline Request request{};
inline Batch batch{};

inline void invalidate() { batch.tree = nullptr; }

// Somente as duas consultas conhecidas usam a poda. Outra chamada,
// inclusive uma aninhada com callback proprio, segue a travessia normal.
struct Scope {
    Request previous = request;
    Scope(const void *callback, const b2Filter &filter) { request = {callback, &filter}; }
    ~Scope() { request = previous; }
};
} // namespace ray_index
