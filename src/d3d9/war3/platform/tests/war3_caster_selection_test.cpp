// Too many casters: the smallest on the screen go, no more of them than
// needed, and none at the edge comes and goes.
#include "../war3_caster_selection.h"

#include <cstdio>
#include <vector>

using dxvk::war3::proxy::CasterSelection;

namespace {
int failures = 0;
void check(bool ok, const char* what, double a = 0, double b = 0) {
  if (ok) return;
  std::printf("FAILED %s (%g, %g)\n", what, a, b);
  ++failures;
}
struct Frame { uint32_t kept = 0; float smallestKept = 1e9f, largestLeft = 0.0f; bool groundKept = true; };
constexpr uint32_t Limit = 1000;
constexpr uint64_t Bytes = 1u << 20;

// `count` objects of radius 260 on a field in front of the eye, and the ground.
Frame frame(CasterSelection& s, uint32_t count, uint32_t ground, uint64_t bytes = 100, float shift = 0.0f) {
  Frame f;
  s.beginFrame();
  for (uint32_t i = 0; i < count; ++i) {
    const float size = 260.0f / (1500.0f + shift + 6000.0f * float(i) / float(count));
    if (s.keeps(size, bytes)) { ++f.kept; f.smallestKept = std::min(f.smallestKept, size); }
    else f.largestLeft = std::max(f.largestLeft, size);
  }
  for (uint32_t i = 0; i < ground; ++i) f.groundKept &= s.keeps(0.0f, bytes);
  f.kept += ground;
  s.endFrame(Limit, Bytes);
  return f;
}
} // namespace

int main() {
  CasterSelection s;
  for (uint32_t n : {0u, 100u, 700u, 749u}) check(frame(s, n, 200).kept == n + 200, "below the limit all stay", n);
  check(s.smallest() == 0.0f, "nothing given up");

  frame(s, 5000, 200);
  for (int i = 0; i < 100; ++i) {
    const Frame f = frame(s, 5000, 200);
    check(f.kept <= Limit, "within the limit from the second frame on", f.kept);
    check(f.kept >= Limit * 0.7, "and not far below it", f.kept);
    check(f.groundKept, "the ground stays");
    check(f.largestLeft <= f.smallestKept, "the smallest go first", f.largestLeft, f.smallestKept);
  }
  // A demand that trembles changes the choice at most once.
  uint32_t changes = 0;
  float last = s.smallest();
  for (int i = 0; i < 200; ++i) {
    frame(s, i % 2 ? 5000 : 4900, 200, 100, i % 3 ? 0.0f : 20.0f);
    changes += s.smallest() != last;
    last = s.smallest();
  }
  check(changes <= 1, "steady", changes);
  frame(s, 500, 200);
  check(frame(s, 500, 200).kept == 700, "all come back when they fit");

  // The bytes are a limit of their own.
  frame(s, 600, 0, 4000);
  const Frame heavy = frame(s, 600, 0, 4000);
  check(heavy.kept * 4000ull <= Bytes && heavy.kept > 100, "bytes", heavy.kept);

  // Only ground, more than the limit: nothing here can help, and nothing breaks.
  s.reset();
  frame(s, 100, 2000);
  check(frame(s, 100, 2000).groundKept, "the ground is never given up");
  for (float odd : {-1.0f, NAN, INFINITY}) check(s.keeps(odd, 1), "an unknown size stays", odd);
  s.reset();
  check(s.keeps(1e-20f, 1), "a tiny one stays while there is room");
  std::printf("caster selection: %s\n", failures ? "FAILED" : "ok");
  return failures ? 1 : 0;
}
