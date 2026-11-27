#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace dxvk::war3::game {
struct FarTypes {
  std::array<uint32_t,16> codes{};
  unsigned count = 0;
  bool contains(uint32_t code) const {
    return std::find(codes.begin(),codes.begin()+count,code) != codes.begin()+count;
  }
};

// The doodad instance table holds the four bytes in file order.
inline bool ParseFarTypes(std::string_view list, FarTypes& result) {
  FarTypes parsed;
  while (!list.empty()) {
    if (list.size()<4 || parsed.count==parsed.codes.size()) return false;
    uint32_t code=0;
    for (unsigned i=0;i<4;++i) {
      const unsigned c=static_cast<unsigned char>(list[i]);
      if (c<33 || c>126 || c==',' || c==';') return false;
      code |= c << (8*i);
    }
    if (parsed.contains(code)) return false;
    parsed.codes[parsed.count++]=code;
    list.remove_prefix(4);
    if (list.empty()) break;
    if (list.front()!=',' || list.size()==1) return false;
    list.remove_prefix(1);
  }
  result=parsed;
  return true;
}
bool SetFarTypes(const FarTypes& types);
void ResetFarTypes();
}
