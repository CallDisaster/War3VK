#include "../war3_game_identity.h"

#include <cstdio>

using dxvk::war3::GameIdentity;
using dxvk::war3::IsGame127a;

int main() {
  struct Case { const char* name; GameIdentity game; bool wanted; };
  const Case cases[] = {
    {"1.27a", {0x56bd0e1cu, 0xcd8000u, {1, 27, 0, 52240}}, true},
    {"1.27a without a version", {0x56bd0e1cu, 0xcd8000u, {}}, true},
    {"1.27a with a section added", {0x56bd0e1cu, 0xcd9000u, {1, 27, 0, 52240}}, true},
    {"1.27b", {0x57000000u, 0xcd9000u, {1, 27, 1, 7085}}, false},
    {"1.27b of the same size", {0x57000000u, 0xcd8000u, {1, 27, 1, 7085}}, false},
    {"another build of 1.27.0", {0x57000000u, 0xcd8000u, {1, 27, 0, 52241}}, false},
    {"1.26a", {0x4d000000u, 0xbb0000u, {1, 26, 0, 6401}}, false},
    {"1.28.5", {0x59000000u, 0xf00000u, {1, 28, 5, 7680}}, false},
    {"2.27.0.52240", {0x59000000u, 0xf00000u, {2, 27, 0, 52240}}, false},
    {"nothing known", {}, false},
  };
  int failed = 0;
  for (const Case& c : cases)
    if (IsGame127a(c.game) != c.wanted) {
      std::printf("FAIL %s\n", c.name);
      ++failed;
    }
  std::printf("game identity: %s\n", failed ? "FAIL" : "PASS");
  return failed ? 1 : 0;
}
