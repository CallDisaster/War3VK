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
//   detailNormal = Sonne\Textures\H\detail\granite_n.png  ; tiling normal map (gl), world-projected
//   detailOrm = Sonne\Textures\H\detail\granite_orm.png   ; tiling glTF ORM map: its variation around
//                                                         ; its own mean scales the type's occlusion and roughness
//   detailAlbedo = Sonne\Textures\H\detail\granite_diff.png ; tiling colour map: its brightness around
//                                                         ; its own mean scales the game's colour
//   detailScale = 256     ; world units per repeat of the detail maps
//   detailStrength = 1    ; how much of the detail is mixed over the type's own maps
//   shader = water        ; draw the type as WarVK's water (a lake mesh); needs no images.
//                         ; The model's layer must blend (filter mode Blend) so it draws after the ground.
//
// The detail maps tile in world space and are projected along the three
// world axes (triplanar), so they need no texture coordinates and do not
// stretch on steep faces; several types may name the same detail maps.
//
// Layered detail: up to four named detail sets on one type, mixed by a
// weight mask in the model's own texture coordinates. A set is its own
// section, shared by any number of types:
//
//   [detail:budd_slab]    ; letters, digits, '_', '-', '.'; at most 64 characters
//   normal = Sonne\Budd\Textures\detailJ\budd_slab_normal.png  ; as detailNormal
//   orm = Sonne\Budd\Textures\detailJ\budd_slab_orm.png        ; as detailOrm
//   albedo = Sonne\Budd\Textures\detailJ\budd_slab_albedo.png  ; as detailAlbedo
//   scale = 80            ; world units per repeat, as detailScale
//
//   [L053]
//   mask = Sonne\Budd\Textures\bd_far00_mask.png  ; RGBA weights (linear 8 bit), in the model's
//                         ; first texture coordinates; each texel's weights are taken relative to the
//                         ; sum of all four, and a channel without a set stands for no detail there;
//                         ; a mask without alpha (or with alpha 255 everywhere) weighs nothing in A
//   detailSets = budd_meadow, budd_slab, budd_talus, budd_joint ; the sets of R, G, B and A; '-' or
//                         ; a shorter list leaves a channel without a set. One set needs no mask (it
//                         ; covers the type); more need one.
//   detailStrength = 0.5  ; as above, for the mixed detail
//
// A type with detailSets uses them instead of its detailNormal, detailOrm,
// detailAlbedo and detailScale. A map may define at most MaxDetailSets sets.
//
// What the host reads, written by the game side into the folder with the
// images: one line per material,
//   material <index> <normal file|-> <orm file|-> normalScale ySign roughness metallic occlusion specular
//            <detail normal file|-> <detail orm file|-> detailScale detailStrength <detail albedo file|-> water
// (older lines end after specular: no detail, after detailStrength: no detail colour, or before water: 0);
// then one line per detail set the materials use and one per layered material:
//   detailset <set> <normal file|-> <orm file|-> <albedo file|-> scale
//   splat <material index> <mask file> <set of R> <set of G> <set of B> <set of A>   (-1: no set)
// A host that does not know these lines skips them; the material line then
// carries the first set as its single detail.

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
inline constexpr uint32_t MaxDetailSets = 64;
inline constexpr uint32_t SplatLayers = 4;   // R, G, B, A of the mask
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

// A game ground draw the map hides (`warvk:v1;terrain.setHidden;b:1`): the
// map's own meshes are its ground, and the game's terrain keeps only pathing
// and the camera's height. The host skips the draw; it casts no shadow.
inline constexpr uint32_t HiddenGroundKind = 0x48494430; // HID0
inline std::array<uint32_t, 4> HiddenGroundTag() {
  return {0u, 1u, HiddenGroundKind, 0u};
}
inline bool MatchesHiddenGround(uint16_t schema, const uint8_t* bytes, size_t size) {
  if (schema != DrawTagSchema || size != 16 || !bytes)
    return false;
  std::array<uint32_t, 4> w;
  std::memcpy(w.data(), bytes, 16);
  return w[0] == 0u && w[1] == 1u && w[2] == HiddenGroundKind && w[3] == 0u;
}

// A layer of the ground, blended over the one below it: alpha there mixes two
// grounds and lets nothing show through. For the host's occlusion grid
// (occlusion_depth.h); a host that does not know the tag draws as before.
inline constexpr uint32_t SolidGroundKind = 0x47524430; // GRD0
inline std::array<uint32_t, 4> SolidGroundTag() {
  return {0u, 1u, SolidGroundKind, 0u};
}
inline bool MatchesSolidGround(uint16_t schema, const uint8_t* bytes, size_t size) {
  const auto tag = SolidGroundTag();
  return schema == DrawTagSchema && size == sizeof(tag) && bytes && !std::memcmp(bytes, tag.data(), sizeof(tag));
}

struct Params {
  float normalScale = 1.0f;
  float ySign = -1.0f;   // the sign of green along the texture's +v (down the image)
  float roughness = 1.0f, metallic = 1.0f, occlusion = 1.0f, specular = 1.0f;
  float detailScale = 256.0f, detailStrength = 1.0f;
  int water = 0;         // 1: the type is drawn as WarVK's water
};

// A named detail set ([detail:name]): archive paths in the map; empty: none.
struct DetailSet {
  std::string name;
  std::string normal, orm, albedo;
  float scale = 256.0f;  // world units per repeat
  bool hasImages() const { return !normal.empty() || !orm.empty() || !albedo.empty(); }
};

using SplatSets = std::array<int32_t, SplatLayers>; // per mask channel: a set index, or -1

struct Material {
  uint32_t rawcode = 0;  // as the game stores it: 'L053' is 0x4C303533
  std::string normal, orm; // archive paths in the map; empty: none
  std::string detailNormal, detailOrm, detailAlbedo;
  std::string mask;      // layered detail: the weight mask; empty: none
  SplatSets sets = {-1, -1, -1, -1}; // into the table's detail sets
  Params params;
  bool layered() const {
    return std::any_of(sets.begin(), sets.end(), [](int32_t s) { return s >= 0; });
  }
  bool hasImages() const {
    return !normal.empty() || !orm.empty() || !detailNormal.empty() || !detailOrm.empty() || !detailAlbedo.empty() ||
           layered();
  }
  bool used() const { return hasImages() || params.water; }
};

// A weight mask without an alpha channel (RGB, JPEG, 24-bit TGA: decoded with
// alpha 255 everywhere) weighs nothing in A. Its alpha is cleared to zero;
// true when it was (BGRA texels).
inline bool ClearOpaqueMaskAlpha(uint8_t* bgra, size_t texels) {
  for (size_t i = 0; i < texels; ++i)
    if (bgra[4 * i + 3] != 255) return false;
  for (size_t i = 0; i < texels; ++i) bgra[4 * i + 3] = 0;
  return texels != 0;
}

inline bool DetailSetName(std::string_view s) {
  if (s.empty() || s.size() > 64) return false;
  for (char c : s)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
          c == '.'))
      return false;
  return true;
}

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
// skipped; a section without any image is dropped. The detail sets the
// materials name go to `detailSets` (sets no material names are dropped).
inline std::vector<Material> ParseTable(std::string_view text, std::vector<std::string>* errors = nullptr,
                                        std::vector<DetailSet>* detailSets = nullptr) {
  std::vector<Material> out;
  std::vector<DetailSet> sets;
  std::vector<std::array<std::string, SplatLayers>> setNames; // by material, '-' or empty: none
  std::vector<size_t> setLines, maskLines;                    // by material: where detailSets, mask were given
  Material* current = nullptr;
  DetailSet* currentSet = nullptr;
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
      currentSet = nullptr;
      const auto close = line.find(']');
      const auto name = close == line.npos ? std::string_view{} : Trim(line.substr(1, close - 1));
      if (name.substr(0, 7) == "detail:") {
        const auto setName = Trim(name.substr(7));
        if (!DetailSetName(setName)) { error(lineNumber, "not a detail set name"); continue; }
        for (auto& s : sets) if (s.name == setName) currentSet = &s;
        if (!currentSet) {
          if (sets.size() >= MaxDetailSets) { error(lineNumber, "too many detail sets"); continue; }
          sets.push_back({});
          currentSet = &sets.back();
          currentSet->name = std::string(setName);
        }
        continue;
      }
      const uint32_t code = Rawcode(name);
      if (!code) { error(lineNumber, "not an object type"); continue; }
      for (auto& m : out) if (m.rawcode == code) current = &m;
      if (!current) {
        if (out.size() >= MaxMaterials) { error(lineNumber, "too many materials"); continue; }
        out.push_back({});
        setNames.emplace_back();
        setLines.push_back(0);
        maskLines.push_back(0);
        current = &out.back();
        current->rawcode = code;
      }
      continue;
    }
    const auto eq = line.find('=');
    if ((!current && !currentSet) || eq == line.npos) { error(lineNumber, "outside a section or without '='"); continue; }
    const auto key = Trim(line.substr(0, eq)), value = Trim(line.substr(eq + 1));
    bool ok = true;
    if (currentSet) {
      if (key == "normal") currentSet->normal = std::string(value);
      else if (key == "orm") currentSet->orm = std::string(value);
      else if (key == "albedo") currentSet->albedo = std::string(value);
      else if (key == "scale") ok = Number(value, 8.0f, 65536.0f, currentSet->scale);
      else { error(lineNumber, "unknown key " + std::string(key)); continue; }
      if (!ok) error(lineNumber, "bad value for " + std::string(key));
      continue;
    }
    auto& p = current->params;
    const size_t at = size_t(current - out.data());
    if (key == "mask") { current->mask = std::string(value); maskLines[at] = lineNumber; }
    else if (key == "detailSets") {
      std::array<std::string, SplatLayers> names;
      size_t count = 0;
      std::string_view rest = value;
      while (ok) {
        const auto comma = rest.find(',');
        const auto item = Trim(rest.substr(0, comma));
        if (count >= SplatLayers || !(item == "-" || DetailSetName(item))) ok = false;
        else names[count++] = std::string(item);
        if (comma == rest.npos) break;
        rest = rest.substr(comma + 1);
      }
      if (ok) { setNames[at] = names; setLines[at] = lineNumber; }
    }
    else if (key == "normal") current->normal = std::string(value);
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
    else if (key == "detailNormal") current->detailNormal = std::string(value);
    else if (key == "detailOrm") current->detailOrm = std::string(value);
    else if (key == "detailAlbedo") current->detailAlbedo = std::string(value);
    else if (key == "detailScale") ok = Number(value, 8.0f, 65536.0f, p.detailScale);
    else if (key == "detailStrength") ok = Number(value, 0.0f, 4.0f, p.detailStrength);
    else if (key == "shader") {
      ok = value == "surface" || value == "water";
      if (ok) p.water = value == "water" ? 1 : 0;
    }
    else { error(lineNumber, "unknown key " + std::string(key)); continue; }
    if (!ok) error(lineNumber, "bad value for " + std::string(key));
  }
  // Detail set names to sets; only the sets some material uses are kept.
  std::vector<int32_t> keptSet(sets.size(), -1);
  std::vector<DetailSet> usedSets;
  for (size_t i = 0; i < out.size(); ++i) {
    auto& m = out[i];
    const size_t line = setLines[i];
    if (!line) {
      if (!m.mask.empty()) { error(maskLines[i], "a mask without detailSets"); m.mask.clear(); }
      continue;
    }
    size_t named = 0;
    for (uint32_t c = 0; c < SplatLayers; ++c) {
      const auto& name = setNames[i][c];
      if (name.empty() || name == "-") continue;
      size_t s = 0;
      while (s < sets.size() && sets[s].name != name) ++s;
      if (s == sets.size()) { error(line, "no detail set " + name); continue; }
      if (!sets[s].hasImages()) { error(line, "detail set " + name + " has no images"); continue; }
      if (keptSet[s] < 0) { keptSet[s] = int32_t(usedSets.size()); usedSets.push_back(sets[s]); }
      m.sets[c] = keptSet[s];
      ++named;
    }
    // One set covers the type; several need a mask to mix them.
    if (named > 1 && m.mask.empty()) {
      error(line, "detailSets with more than one set needs a mask; only the first is used");
      bool first = true;
      for (auto& s : m.sets) {
        if (s >= 0 && !first) s = -1;
        if (s >= 0) first = false;
      }
    }
    if (m.layered() && (!m.detailNormal.empty() || !m.detailOrm.empty() || !m.detailAlbedo.empty()))
      error(line, "detailSets replaces detailNormal, detailOrm and detailAlbedo");
  }
  std::vector<Material> kept;
  for (auto& m : out) {
    if (!m.used()) { if (errors) errors->push_back("a type without images"); continue; }
    kept.push_back(std::move(m));
  }
  if (detailSets) *detailSets = std::move(usedSets);
  return kept;
}

struct Entry {
  uint32_t index = 0;
  std::string normal, orm; // file names in the manifest's folder; empty: none
  std::string detailNormal, detailOrm, detailAlbedo;
  std::string mask;        // layered detail (a splat line); empty: none
  SplatSets sets = {-1, -1, -1, -1}; // into the manifest's detail sets
  Params params;
  bool layered() const {
    return std::any_of(sets.begin(), sets.end(), [](int32_t s) { return s >= 0; });
  }
};

struct ManifestSet {
  uint32_t index = 0;
  std::string normal, orm, albedo; // file names in the manifest's folder; empty: none
  float scale = 256.0f;
};

inline std::string DetailSetLine(uint32_t index, const std::string& normal, const std::string& orm,
                                 const std::string& albedo, float scale) {
  const auto name = [](const std::string& s) { return s.empty() ? std::string("-") : s; };
  char number[32];
  std::snprintf(number, sizeof(number), " %.4f\n", scale);
  return "detailset " + std::to_string(index) + " " + name(normal) + " " + name(orm) + " " + name(albedo) + number;
}

inline std::string SplatLine(uint32_t material, const std::string& mask, const SplatSets& sets) {
  std::string line = "splat " + std::to_string(material) + " " + (mask.empty() ? std::string("-") : mask);
  for (int32_t s : sets) line += " " + std::to_string(s);
  return line + "\n";
}

inline std::string ManifestLine(uint32_t index, const std::string& normal, const std::string& orm,
                                const std::string& detailNormal, const std::string& detailOrm,
                                const std::string& detailAlbedo, const Params& p) {
  const auto name = [](const std::string& s) { return s.empty() ? std::string("-") : s; };
  char buffer[256];
  std::snprintf(buffer, sizeof(buffer), " %.4f %.1f %.4f %.4f %.4f %.4f", p.normalScale, p.ySign,
                p.roughness, p.metallic, p.occlusion, p.specular);
  char detail[96];
  std::snprintf(detail, sizeof(detail), " %.4f %.4f ", p.detailScale, p.detailStrength);
  return "material " + std::to_string(index) + " " + name(normal) + " " + name(orm) + buffer + " " +
         name(detailNormal) + " " + name(detailOrm) + detail + name(detailAlbedo) + " " +
         std::to_string(p.water ? 1 : 0) + "\n";
}

// File names are the game side's own: letters, digits and one dot.
inline bool PlainFileName(std::string_view s) {
  if (s.empty() || s.size() > 64 || s == "-") return false;
  for (char c : s)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_')) return false;
  return s.find("..") == s.npos;
}

inline bool ManifestFile(const char* s, std::string& to) {
  if (!*s || !std::strcmp(s, "-")) return true;
  if (!PlainFileName(s)) return false;
  to = s;
  return true;
}

// The detail set lines (layered detail); a bad line is skipped.
inline std::vector<ManifestSet> ParseManifestSets(std::string_view text) {
  std::vector<ManifestSet> out;
  while (!text.empty() && out.size() < MaxDetailSets) {
    const auto end = text.find('\n');
    std::string line(text.substr(0, end));
    text = end == text.npos ? std::string_view{} : text.substr(end + 1);
    char normal[72] = {}, orm[72] = {}, albedo[72] = {};
    unsigned index = 0;
    ManifestSet s;
    if (std::sscanf(line.c_str(), "detailset %u %71s %71s %71s %f", &index, normal, orm, albedo, &s.scale) != 5)
      continue;
    if (index >= MaxDetailSets || !std::isfinite(s.scale) || s.scale < 8.0f) continue;
    if (!ManifestFile(normal, s.normal) || !ManifestFile(orm, s.orm) || !ManifestFile(albedo, s.albedo)) continue;
    s.index = index;
    out.push_back(std::move(s));
  }
  return out;
}

inline std::vector<Entry> ParseManifest(std::string_view text) {
  std::vector<Entry> out;
  struct Splat { unsigned material; std::string mask; SplatSets sets; };
  std::vector<Splat> splats;
  while (!text.empty()) {
    const auto end = text.find('\n');
    std::string line(text.substr(0, end));
    text = end == text.npos ? std::string_view{} : text.substr(end + 1);
    if (line.compare(0, 6, "splat ") == 0) {
      char mask[72] = {};
      Splat s{};
      if (splats.size() >= MaxMaterials ||
          std::sscanf(line.c_str(), "splat %u %71s %d %d %d %d", &s.material, mask, &s.sets[0], &s.sets[1],
                      &s.sets[2], &s.sets[3]) != 6 || !ManifestFile(mask, s.mask))
        continue;
      bool ok = true;
      for (auto& v : s.sets) ok = ok && v >= -1 && v < int32_t(MaxDetailSets);
      if (ok) splats.push_back(std::move(s));
      continue;
    }
    if (out.size() >= MaxMaterials) continue;
    char normal[72] = {}, orm[72] = {}, detailNormal[72] = {}, detailOrm[72] = {}, detailAlbedo[72] = {};
    unsigned index = 0;
    Entry e;
    auto& p = e.params;
    const int fields = std::sscanf(line.c_str(), "material %u %71s %71s %f %f %f %f %f %f %71s %71s %f %f %71s %d",
                                   &index, normal, orm, &p.normalScale, &p.ySign, &p.roughness, &p.metallic,
                                   &p.occlusion, &p.specular, detailNormal, detailOrm, &p.detailScale,
                                   &p.detailStrength, detailAlbedo, &p.water);
    if (fields != 9 && fields != 13 && fields != 14 && fields != 15)
      continue;
    if (index >= MaxMaterials || !std::isfinite(p.detailScale) || p.detailScale < 8.0f) continue;
    if (p.water != 0 && p.water != 1) continue;
    e.index = index;
    if (!ManifestFile(normal, e.normal) || !ManifestFile(orm, e.orm) || !ManifestFile(detailNormal, e.detailNormal) ||
        !ManifestFile(detailOrm, e.detailOrm) || !ManifestFile(detailAlbedo, e.detailAlbedo))
      continue;
    if (e.normal.empty() && e.orm.empty() && e.detailNormal.empty() && e.detailOrm.empty() && e.detailAlbedo.empty() &&
        !p.water)
      continue;
    out.push_back(std::move(e));
  }
  // A splat line replaces its material's single detail with the sets.
  for (auto& s : splats)
    for (auto& e : out)
      if (e.index == s.material && !e.params.water) { e.mask = s.mask; e.sets = s.sets; }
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
