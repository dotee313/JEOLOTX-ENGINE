#ifndef TERRAFORGE_RENDER_PARTICLES_HPP
#define TERRAFORGE_RENDER_PARTICLES_HPP

// Small deterministic CPU particle system. Drift is derived from the spawn
// inputs and seedHint only -- there is no global random number generator.

#include <algorithm>
#include <cstddef>
#include <vector>

#include "terraforge/core/Types.hpp"

namespace tf {

struct Particle {
  f32 x = 0.f;
  f32 y = 0.f;
  f32 vx = 0.f;
  f32 vy = 0.f;
  f32 life = 0.f;
  f32 maxLife = 1.f;
  u8 kind = 0;  // 0 smoke, 1 dust, 2 spark, 3 rain, 4 snow
};

namespace particle_detail {

inline u32 hash(u32 seedHint, u8 kind, u32 salt) noexcept {
  u32 h = seedHint * 0x9E3779B9u;
  h ^= (static_cast<u32>(kind) + 1u) * 0x85EBCA6Bu;
  h ^= (salt + 1u) * 0xC2B2AE35u;
  h ^= h >> 16;
  h *= 0x7FEB352Du;
  h ^= h >> 15;
  h *= 0x846CA68Bu;
  h ^= h >> 16;
  return h;
}

inline f32 unit(u32 hashValue) noexcept {
  return static_cast<f32>(hashValue & 0x00FFFFFFu) /
         static_cast<f32>(0x01000000u);
}

inline f32 signedUnit(u32 hashValue) noexcept {
  return 2.f * unit(hashValue) - 1.f;
}

inline f32 gravityFor(u8 kind) noexcept {
  switch (kind) {
    case 0: return -3.f;   // smoke rises
    case 1: return 0.f;    // dust drifts sideways
    case 2: return 25.f;   // sparks arc downwards
    case 3: return 60.f;   // rain falls quickly
    case 4: return 4.f;    // snow settles slowly
    default: return 0.f;
  }
}

}  // namespace particle_detail

class ParticleSystem {
 public:
  void spawn(u8 kind, f32 x, f32 y, f32 vx, f32 vy, f32 life,
             unsigned seedHint = 0) {
    if (particles_.size() >= kMaxParticles) return;

    Particle particle;
    particle.kind = kind;
    particle.x = x;
    particle.y = y;
    particle.vx = vx;
    particle.vy = vy;
    particle.maxLife = std::max(0.001f, life);
    particle.life = particle.maxLife;

    const u32 seed = seedHint ^ (static_cast<u32>(kind) * 0x9E3779B9u);
    const f32 jitterX = particle_detail::signedUnit(
        particle_detail::hash(seed, kind, 1u));
    const f32 jitterY = particle_detail::signedUnit(
        particle_detail::hash(seed, kind, 2u));
    const f32 positive = particle_detail::unit(
        particle_detail::hash(seed, kind, 3u));

    switch (kind) {
      case 0:  // smoke
        particle.vx += 6.f * jitterX;
        particle.vy -= 8.f + 4.f * positive;
        break;
      case 1:  // dust
        particle.vx += 14.f * jitterX;
        particle.vy += 2.f * jitterY;
        break;
      case 2:  // spark
        particle.vx += 18.f * jitterX;
        particle.vy += 6.f + 8.f * positive;
        break;
      case 3:  // rain
        particle.vx += 2.f * jitterX;
        particle.vy += 40.f + 10.f * positive;
        break;
      default:  // snow and unknown kinds
        particle.vx += 5.f * jitterX;
        particle.vy += 6.f + 3.f * positive;
        break;
    }

    particles_.push_back(particle);
  }

  void update(f32 dt) {
    const f32 step = std::max(0.f, dt);
    for (Particle& particle : particles_) {
      particle.vy += particle_detail::gravityFor(particle.kind) * step;
      particle.x += particle.vx * step;
      particle.y += particle.vy * step;
      particle.life -= step;
    }
    particles_.erase(
        std::remove_if(particles_.begin(), particles_.end(),
                       [](const Particle& particle) { return particle.life <= 0.f; }),
        particles_.end());
  }

  void clear() { particles_.clear(); }

  std::size_t size() const { return particles_.size(); }

  const std::vector<Particle>& all() const { return particles_; }

 private:
  static constexpr std::size_t kMaxParticles = 4096;
  std::vector<Particle> particles_;
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_PARTICLES_HPP
