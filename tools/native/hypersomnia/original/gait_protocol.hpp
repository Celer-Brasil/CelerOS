#pragma once
// A consulta nao cria a tarefa. Os comandos 2/3 continuam usando o Frame de 4900 bytes.
namespace gait {
constexpr int Query = 7, Step = 8, Dispatch = 9;
constexpr unsigned Version = 17;
} // namespace gait

// Blobs anteriores continuam com os comandos 2/3 ou 8/9, sem ampliar o destino.
namespace feed {
constexpr int Query = 10, Step = 11, Dispatch = 12;
constexpr unsigned Version = 21;
} // namespace feed

namespace spectate {
constexpr int Query = 13, Step = 14, Dispatch = 15;
constexpr unsigned Version = 22;
} // namespace spectate

namespace practice {
constexpr int Query = 17, Refill = 18;
constexpr unsigned Version = 25;
} // namespace practice

namespace belt {
constexpr int Query = 19, Step = 20, Dispatch = 21;
constexpr unsigned Version = 26;
} // namespace belt

namespace recall {
constexpr int Query = 22;
constexpr unsigned Version = 27;
} // namespace recall

namespace aquarium {
constexpr int Query = 23, Step = 24, Dispatch = 25, Open = 26;
constexpr unsigned Version = 28;
} // namespace aquarium

namespace sparks {
constexpr int Query = 27, Step = 28, Dispatch = 29;
constexpr unsigned Version = 29;
} // namespace sparks

namespace muzzle {
constexpr int Query = 30, Step = 31, Dispatch = 32;
constexpr unsigned Version = 30;
} // namespace muzzle
