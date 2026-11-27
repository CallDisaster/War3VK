#pragma once

// Map-authored surface materials for the game's own models: a tangent-space
// normal map and an occlusion/roughness/metalness map (the glTF channel layout)
// per object type. The game side reads the map's table (WarVK\materials.ini),
// copies the images out of the map into a folder the x64 host reads and tags
// each world draw of a listed type with a DrawTag. The host shades a tagged
// fixed-function draw with the material and draws anything it cannot shade as
// before. Older hosts ignore the tag: the map then looks as it always did.
//
// The table, one section per object type (its four-character rawcode):
//
//   [L053]
//   normal = Sonne\Textures\cliff_nor_gl.jpg   ; tangent-space normal map
//   orm = Sonne\Textures\cliff_arm.jpg         ; R occlusion, G roughness, B metalness
//   normalY = gl          ; gl: green points up the image (Blender, glTF); dx: down
//   normalScale = 1       ; strength of the map's bumps
//   roughness = 1         ; multiplies the map's green channel (1 without a map)
//   metallic = 1          ; multiplies the map's blue channel (0 without a map)
//   occlusion = 1         ; how much of the map's red channel darkens the ambient light
//   specular = 1          ; overall strength of the sun's highlight
//
// What the host reads, written by the game side into the folder with the
// images: one line per material,
//   material <index> <normal file|-> <orm file|-> normalScale ySign roughness metallic occlusion specular

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace dxvk::war3::materials {

inline constexpr uint16_t DrawTagSchema = 1;
inline constexpr uint32_t Kind = 0x50425230; // PBR0
inline constexpr uint32_t MaxMaterials = 256;
inline constexpr const char* TablePath = "WarVK\\materials.ini";
inline constexpr const char* ManifestName = "manifest.txt";

// The 16-byte DrawTag: object (generation, index), kind, flags.
inline std::array<uint32_t, 4> Tag(uint32_t generation, uint32_t index) {
  return {index, generation, Kind, 0u};
}
inline bool Matches(uint16_t schema, const uint8_t* bytes, size_t size, uint32_t& generation, uint32_t& index) {
  if (schema != DrawTagSchema || size != 16 || !bytes)
    return false;
  std::array<uint32_t, 4> w;
  std::memcpy(w.data(), bytes, 16);
  if (w[2] != Kind || w[3] != 0u || !w[1] || w[0] >= MaxMaterials)
    return false;
  generation = w[1];
  index = w[0];
  return true;
}

struct Params {
  float normalScale = 1.0f;
  float ySign = -1.0f;   // the sign of green along the texture's +v (down the image)
  float roughness = 1.0f, metallic = 1.0f, occlusion = 1.0f, specular = 1.0f;
};

struct Material {
  uint32_t rawcode = 0;  // as the game stores it: 'L053' is 0x4C303533
  std::string normal, orm; // archive paths in the map; empty: none
  Params params;
};

inline std::string_view Trim(std::string_view s) {
  const auto b = s.find_first_not_of(" \t\r\n");
  if (b == s.npos) return {};
  return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}

inline uint32_t Rawcode(std::string_view s) {
  if (s.size() != 4) return 0;
  uint32_t v = 0;
  for (char c : s) {
    if (c <= ' ' || c > '~') return 0;
    v = (v << 8) | uint8_t(c);
  }
  return v;
}

inline bool Number(std::string_view text, float lo, float hi, float& out) {
  std::string s(text);
  char* end = nullptr;
  const float v = std::strtof(s.c_str(), &end);
  if (end == s.c_str() || *end || !std::isfinite(v) || v < lo || v > hi) return false;
  out = v;
  return true;
}

// The map's table. Unknown keys, bad numbers and bad sections are reported and
// skipped; a section without any image is dropped.
inline std::vector<Material> ParseTable(std::string_view text, std::vector<std::string>* errors = nullptr) {
  std::vector<Material> out;
  Material* current = nullptr;
  const auto error = [&](size_t line, const std::string& what) {
    if (errors) errors->push_back("line " + std::to_string(line) + ": " + what);
  };
  if (text.substr(0, 3) == "\xef\xbb\xbf") text.remove_prefix(3);
  size_t lineNumber = 0;
  while (!text.empty()) {
    ++lineNumber;
    const auto end = text.find('\n');
    std::string_view line = text.substr(0, end);
    text = end == text.npos ? std::string_view{} : text.substr(end + 1);
    if (const auto c = line.find_first_of(";#"); c != line.npos) line = line.substr(0, c);
    line = Trim(line);
    if (line.empty()) continue;
    if (line.front() == '[') {
      current = nullptr;
      const auto close = line.find(']');
      const uint32_t code = close == line.npos ? 0 : Rawcode(Trim(line.substr(1, close - 1)));
      if (!code) { error(lineNumber, "not an object type"); continue; }
      for (auto& m : out) if (m.rawcode == code) current = &m;
      if (!current) {
        if (out.size() >= MaxMaterials) { error(lineNumber, "too many materials"); continue; }
        out.push_back({});
        current = &out.back();
        current->rawcode = code;
      }
      continue;
    }
    const auto eq = line.find('=');
    if (!current || eq == line.npos) { error(lineNumber, "outside a section or without '='"); continue; }
    const auto key = Trim(line.substr(0, eq)), value = Trim(line.substr(eq + 1));
    auto& p = current->params;
    bool ok = true;
    if (key == "normal") current->normal = std::string(value);
    else if (key == "orm") current->orm = std::string(value);
    else if (key == "normalY") {
      ok = value == "gl" || value == "dx";
      if (ok) p.ySign = value == "gl" ? -1.0f : 1.0f;
    }
    else if (key == "normalScale") ok = Number(value, 0.0f, 8.0f, p.normalScale);
    else if (key == "roughness") ok = Number(value, 0.0f, 4.0f, p.roughness);
    else if (key == "metallic") ok = Number(value, 0.0f, 1.0f, p.metallic);
    else if (key == "occlusion") ok = Number(value, 0.0f, 1.0f, p.occlusion);
    else if (key == "specular") ok = Number(value, 0.0f, 4.0f, p.specular);
    else { error(lineNumber, "unknown key " + std::string(key)); continue; }
    if (!ok) error(lineNumber, "bad value for " + std::string(key));
  }
  std::vector<Material> kept;
  for (auto& m : out) {
    if (m.normal.empty() && m.orm.empty()) { if (errors) errors->push_back("a type without images"); continue; }
    kept.push_back(std::move(m));
  }
  return kept;
}

struct Entry {
  uint32_t index = 0;
  std::string normal, orm; // file names in the manifest's folder; empty: none
  Params params;
};

inline std::string ManifestLine(uint32_t index, const std::string& normal, const std::string& orm, const Params& p) {
  char buffer[256];
  std::snprintf(buffer, sizeof(buffer), " %.4f %.1f %.4f %.4f %.4f %.4f\n", p.normalScale, p.ySign,
                p.roughness, p.metallic, p.occlusion, p.specular);
  return "material " + std::to_string(index) + " " + (normal.empty() ? "-" : normal) + " " +
         (orm.empty() ? "-" : orm) + buffer;
}

// File names are the game side's own: letters, digits and one dot.
inline bool PlainFileName(std::string_view s) {
  if (s.empty() || s.size() > 64 || s == "-") return false;
  for (char c : s)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_')) return false;
  return s.find("..") == s.npos;
}

inline std::vector<Entry> ParseManifest(std::string_view text) {
  std::vector<Entry> out;
  while (!text.empty() && out.size() < MaxMaterials) {
    const auto end = text.find('\n');
    std::string line(text.substr(0, end));
    text = end == text.npos ? std::string_view{} : text.substr(end + 1);
    char normal[72] = {}, orm[72] = {};
    unsigned index = 0;
    Entry e;
    auto& p = e.params;
    if (std::sscanf(line.c_str(), "material %u %71s %71s %f %f %f %f %f %f", &index, normal, orm,
                    &p.normalScale, &p.ySign, &p.roughness, &p.metallic, &p.occlusion, &p.specular) != 9)
      continue;
    if (index >= MaxMaterials) continue;
    e.index = index;
    if (std::strcmp(normal, "-")) { if (!PlainFileName(normal)) continue; e.normal = normal; }
    if (std::strcmp(orm, "-")) { if (!PlainFileName(orm)) continue; e.orm = orm; }
    if (e.normal.empty() && e.orm.empty()) continue;
    out.push_back(std::move(e));
  }
  return out;
}

// A doodad of the map (war3map.doo, versions 7 and 8). The game draws the
// map's doodads with the terrain and without any object identity, so a doodad
// draw is known by where its world matrix puts it.
struct Placement {
  uint32_t rawcode = 0;  // as Rawcode() packs it
  float x = 0.0f, y = 0.0f, z = 0.0f;
};

// The doodads of the listed types (rawcodes sorted ascending); false when the
// file is not a doodad file or ends early.
inline bool ParsePlacements(std::string_view data, const std::vector<uint32_t>& sortedTypes,
                            std::vector<Placement>& out) {
  const auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, data.data() + o, 4); return v; };
  const auto f32 = [&](size_t o) { float v; std::memcpy(&v, data.data() + o, 4); return v; };
  if (data.size() < 16 || data.substr(0, 4) != "W3do") return false;
  const uint32_t version = u32(4), count = u32(12);
  if ((version != 7 && version != 8) || count > (data.size() - 16) / 42) return false;
  size_t o = 16;
  for (uint32_t i = 0; i < count; ++i) {
    if (o + 42 > data.size()) return false;
    const uint32_t code = Rawcode(data.substr(o, 4));
    const float x = f32(o + 8), y = f32(o + 12), z = f32(o + 16);
    o += 38;
    if (version == 8) {
      if (o + 8 > data.size()) return false;
      const uint32_t sets = u32(o + 4);
      o += 8;
      for (uint32_t s = 0; s < sets; ++s) {
        if (o + 4 > data.size()) return false;
        const uint32_t items = u32(o);
        if (items > (data.size() - o - 4) / 8) return false;
        o += 4 + size_t(items) * 8;
      }
    }
    if (o + 4 > data.size()) return false;
    o += 4; // the editor's id
    if (code && std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
        std::binary_search(sortedTypes.begin(), sortedTypes.end(), code))
      out.push_back({code, x, y, z});
  }
  return true;
}

} // namespace dxvk::war3::materials
