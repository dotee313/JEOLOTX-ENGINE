#ifndef TERRAFORGE_CORE_TYPES_HPP
#define TERRAFORGE_CORE_TYPES_HPP

#include <cstdint>

namespace tf {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

using i8 = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;

using f32 = float;
using f64 = double;

constexpr int TILE_SIZE = 1;
constexpr int CHUNK_SIZE = 64;

struct Vec2i {
  int x = 0;
  int y = 0;
};

}  // namespace tf

#endif  // TERRAFORGE_CORE_TYPES_HPP
