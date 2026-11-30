#ifndef TERRAFORGE_CORE_ENTITY_HPP
#define TERRAFORGE_CORE_ENTITY_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Types.hpp"

namespace tf {

enum class EntityType : u8 { Settlement = 0, Army = 1, Bandit = 2 };

struct Entity {
  u64 id = 0;
  EntityType type = EntityType::Settlement;
  f32 x = 0.f;
  f32 y = 0.f;
  int owner = -1;
  f32 hp = 100.f;
};

class EntityRegistry {
 public:
  Entity& spawn(EntityType type, f32 x, f32 y, int owner = -1, f32 hp = 100.f) {
    Entity entity;
    entity.id = nextId_++;
    entity.type = type;
    entity.x = x;
    entity.y = y;
    entity.owner = owner;
    entity.hp = hp;
    entities_.push_back(entity);
    return entities_.back();
  }

  bool remove(u64 id) {
    for (std::size_t i = 0; i < entities_.size(); ++i) {
      if (entities_[i].id == id) {
        entities_.erase(entities_.begin() + static_cast<std::ptrdiff_t>(i));
        return true;
      }
    }
    return false;
  }

  const Entity* get(u64 id) const {
    for (const Entity& entity : entities_) {
      if (entity.id == id) {
        return &entity;
      }
    }
    return nullptr;
  }

  std::size_t size() const { return entities_.size(); }

  const std::vector<Entity>& all() const { return entities_; }

 private:
  std::vector<Entity> entities_;
  u64 nextId_ = 1;
};

}  // namespace tf

#endif  // TERRAFORGE_CORE_ENTITY_HPP
