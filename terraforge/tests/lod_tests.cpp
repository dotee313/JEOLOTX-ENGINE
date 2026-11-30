#include <cstdint>
#include <iostream>
#include <vector>

#include "terraforge/sim/SimScheduler.hpp"

static int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (condition) {                                                           \
      std::cout << "PASS: " #condition "\n";                                    \
    } else {                                                                    \
      std::cerr << "FAIL: " #condition " (line " << __LINE__ << ")\n";          \
      ++failures;                                                               \
    }                                                                          \
  } while (false)

namespace {

constexpr float kChunk = static_cast<float>(tf::CHUNK_SIZE);

void bucketCounts(const tf::SimScheduler& scheduler, int cols, int rows,
                  int& near, int& mid, int& far, int& veryFar) {
  near = mid = far = veryFar = 0;
  for (int cy = 0; cy < rows; ++cy) {
    for (int cx = 0; cx < cols; ++cx) {
      switch (scheduler.period(cx, cy)) {
        case 1:
          ++near;
          break;
        case 4:
          ++mid;
          break;
        case 16:
          ++far;
          break;
        case 64:
          ++veryFar;
          break;
        default:
          break;
      }
    }
  }
}

bool sameClassification(const tf::SimScheduler& a, const tf::SimScheduler& b,
                        int cols, int rows) {
  if (a.nearChunks() != b.nearChunks() || a.farChunks() != b.farChunks()) {
    return false;
  }
  for (int cy = 0; cy < rows; ++cy) {
    for (int cx = 0; cx < cols; ++cx) {
      if (a.period(cx, cy) != b.period(cx, cy)) {
        return false;
      }
    }
  }
  return true;
}

void testBasicPeriods() {
  tf::SimScheduler s(8, 8);
  CHECK(s.period(0, 0) == 1);
  CHECK(s.period(2, 2) == 1);
  CHECK(s.period(4, 0) == 4);
  CHECK(s.period(7, 7) == 16 || s.period(7, 7) == 64);
  CHECK(!s.shouldTick(-1, 0, 0));
  CHECK(!s.shouldTick(8, 0, 1));
  CHECK(!s.shouldTick(0, -1, 4));
  CHECK(!s.shouldTick(0, 8, 16));
  CHECK(s.shouldTick(0, 0, 7));
  CHECK(s.period(20, 20) == 64);
}

void testTickPattern() {
  tf::SimScheduler s(8, 8);
  CHECK(s.period(3, 0) == 4);   // distance 3 -> mid
  CHECK(s.period(6, 0) == 16);  // distance 6 -> far

  bool midOk = true;
  bool farOk = true;
  bool nearOk = true;
  for (int tick = 0; tick < 64; ++tick) {
    midOk = midOk && (s.shouldTick(3, 0, tick) == (tick % 4 == 0));
    farOk = farOk && (s.shouldTick(6, 0, tick) == (tick % 16 == 0));
    nearOk = nearOk && s.shouldTick(0, 0, tick);
  }
  CHECK(midOk);
  CHECK(farOk);
  CHECK(nearOk);
  CHECK(s.shouldTick(6, 0, 32));
  CHECK(!s.shouldTick(6, 0, 33));
}

void testCameraMove() {
  tf::SimScheduler s(8, 8);
  CHECK(s.period(0, 0) == 1);
  CHECK(s.period(7, 7) == 16);
  CHECK(s.nearChunks() == 9);

  s.update({7.f * kChunk + 63.f, 7.f * kChunk + 10.f});
  CHECK(s.period(7, 7) == 1);
  CHECK(s.period(0, 0) == 16);
  CHECK(s.nearChunks() == 9);
  CHECK(s.shouldTick(7, 7, 13));
  CHECK(!s.shouldTick(0, 0, 13));

  s.update({3.f * kChunk + 1.f, 3.f * kChunk + 1.f});
  CHECK(s.period(3, 3) == 1);
  CHECK(s.period(0, 0) == 4);
  CHECK(s.period(7, 7) == 4);
}

void testAttention() {
  tf::SimScheduler s(16, 16);
  CHECK(s.period(15, 15) == 64);
  const int before = s.nearChunks();
  s.setAttention(15, 15);
  CHECK(s.period(15, 15) == 1);
  CHECK(s.nearChunks() == before + 1);
  CHECK(s.shouldTick(15, 15, 17));
  CHECK(s.shouldTick(15, 15, 255));

  for (int i = 0; i < 255; ++i) {
    s.update({0.f, 0.f});
  }
  CHECK(s.period(15, 15) == 1);
  CHECK(s.shouldTick(15, 15, 31));

  s.update({0.f, 0.f});  // 256th update expires the override
  CHECK(s.period(15, 15) == 64);
  CHECK(s.nearChunks() == before);
  CHECK(!s.shouldTick(15, 15, 15));
  CHECK(s.shouldTick(15, 15, 64));

  s.update({0.f, 0.f});
  CHECK(s.period(15, 15) == 64);

  s.setAttention(-1, 0);  // out-of-range attention is ignored
  s.setAttention(16, 16);
  CHECK(s.period(15, 15) == 64);
}

void testCountsConsistency() {
  tf::SimScheduler s(12, 12);
  const std::vector<tf::CameraFocus> trace = {
      {0.f, 0.f},
      {7.f * kChunk + 5.f, 5.f * kChunk - 2.f},
      {11.f * kChunk, 11.f * kChunk},
      {-1.f, -1.f},
      {600.f, 120.f},
  };
  for (const tf::CameraFocus& focus : trace) {
    s.update(focus);
    int near = 0;
    int mid = 0;
    int far = 0;
    int veryFar = 0;
    bucketCounts(s, 12, 12, near, mid, far, veryFar);
    CHECK(s.nearChunks() == near);
    CHECK(s.farChunks() == far);
    CHECK(near + mid + far + veryFar == 12 * 12);
    CHECK(s.nearChunks() + s.farChunks() + mid + veryFar == 12 * 12);
  }
}

void testReset() {
  tf::SimScheduler s(8, 8);
  s.update({7.f * kChunk, 7.f * kChunk});
  s.setAttention(7, 7);
  CHECK(s.period(7, 7) == 1);

  s.reset();
  CHECK(s.period(0, 0) == 1);
  CHECK(s.period(7, 7) == 16);
  CHECK(s.nearChunks() == 9);
  CHECK(s.shouldTick(7, 7, 5) == false);
  for (int i = 0; i < 300; ++i) {
    s.update({0.f, 0.f});
  }
  CHECK(s.period(7, 7) == 16);  // attention did not survive reset()
}

void testDeterminism() {
  tf::SimScheduler a(16, 16);
  tf::SimScheduler b(16, 16);
  tf::SimScheduler c(16, 16);
  const std::vector<tf::CameraFocus> trace = {
      {0.f, 0.f},
      {2.f * kChunk + 7.f, 1.f * kChunk + 3.f},
      {-kChunk, 4.f * kChunk},
      {9.f * kChunk, 9.f * kChunk},
      {15.f * kChunk, 15.f * kChunk},
  };

  bool identical = true;
  for (std::size_t i = 0; i < trace.size(); ++i) {
    a.update(trace[i]);
    b.update(trace[i]);
    c.update({trace[i].x + 1.f, trace[i].y + 1.f});
    if (i == 2) {
      a.setAttention(4, 4);
      b.setAttention(4, 4);
    }
    identical = identical && sameClassification(a, b, 16, 16);
  }
  CHECK(identical);
  CHECK(!sameClassification(a, c, 16, 16));
}

}  // namespace

int main() {
  testBasicPeriods();
  testTickPattern();
  testCameraMove();
  testAttention();
  testCountsConsistency();
  testReset();
  testDeterminism();

  if (failures == 0) {
    std::cout << "ALL LOD TESTS PASSED\n";
    return 0;
  }
  std::cerr << failures << " LOD TEST(S) FAILED\n";
  return 1;
}
