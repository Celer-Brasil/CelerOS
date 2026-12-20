#pragma once
#include <cstdint>
#include "augs/misc/portable_hash.h"
inline uint64_t portable_hash(int x) { return portable_hash(static_cast<int32_t>(x)); }
inline uint64_t portable_hash(unsigned x) { return portable_hash(static_cast<uint32_t>(x)); }
