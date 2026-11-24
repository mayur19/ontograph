// Deterministic random numbers. Every generated object, link and query is a
// pure function of (seed, position), so any slice of the data set can be
// regenerated without producing the rest.
#pragma once

#include <cmath>
#include <cstdint>

namespace og {

inline uint64_t splitmix64(uint64_t& state) {
  uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}

inline uint64_t mix(uint64_t a, uint64_t b) {
  uint64_t s = a ^ (b * 0xD1B54A32D192ED03ULL);
  return splitmix64(s);
}

class Rng {
 public:
  explicit Rng(uint64_t seed) : state_(seed) {}

  uint64_t next() { return splitmix64(state_); }
  double unit() { return static_cast<double>(next() >> 11) * 0x1.0p-53; }
  uint64_t below(uint64_t n) { return n == 0 ? 0 : next() % n; }
  bool chance(double p) { return unit() < p; }
  int64_t range(int64_t lo, int64_t hi) {  // inclusive
    return lo + static_cast<int64_t>(below(static_cast<uint64_t>(hi - lo + 1)));
  }
  // power_law returns an index in [0, n) heavily skewed towards 0. A small
  // number of "popular" objects receive most of the links.
  uint64_t power_law(uint64_t n, double skew = 2.5) {
    if (n == 0) return 0;
    uint64_t i = static_cast<uint64_t>(static_cast<double>(n) * std::pow(unit(), skew));
    return i >= n ? n - 1 : i;
  }

 private:
  uint64_t state_;
};

}  // namespace og
