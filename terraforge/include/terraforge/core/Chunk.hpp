#ifndef TERRAFORGE_CORE_CHUNK_HPP
#define TERRAFORGE_CORE_CHUNK_HPP

#include <algorithm>
#include <array>
#include <cstddef>

#include "Tile.hpp"
#include "Types.hpp"

namespace tf {

struct Chunk {
  Vec2i coord{};
  std::array<Tile, CHUNK_SIZE * CHUNK_SIZE> tiles{};
  bool dirty = true;

  Tile& at(int lx, int ly) {
    const int x = std::clamp(lx, 0, CHUNK_SIZE - 1);
    const int y = std::clamp(ly, 0, CHUNK_SIZE - 1);
    return tiles[static_cast<std::size_t>(y) * CHUNK_SIZE + static_cast<std::size_t>(x)];
  }

  const Tile& at(int lx, int ly) const {
    const int x = std::clamp(lx, 0, CHUNK_SIZE - 1);
    const int y = std::clamp(ly, 0, CHUNK_SIZE - 1);
    return tiles[static_cast<std::size_t>(y) * CHUNK_SIZE + static_cast<std::size_t>(x)];
  }
};

}  // namespace tf

#endif  // TERRAFORGE_CORE_CHUNK_HPP
