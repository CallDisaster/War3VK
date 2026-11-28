// war3_proxy_materials.cpp - see war3_proxy_materials.h

#include "war3_proxy_materials.h"

#include "war3_proxy_diag.h"
#include "war3_proxy_mode.h"
#include "../core/war3_file_manager.h"
#include "../effects/war3_surface_materials.h"
#include "../render/war3_render_objects.h"
#include "../render/war3_render_state.h"
#include "../state/war3_render_state.h"
#include "../../d3d9_war3_hook.h"
#include "../../../util/log/log.h"
#include "../../../util/util_env.h"
#include "../../../util/util_string.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <vector>

namespace dxvk::war3::proxy {

namespace {

namespace mat = materials;
namespace fs = std::filesystem;
using Category = War3RenderState::StageCategory;

struct Spot {
  float x, y, z;
  uint32_t rawcode, material;
};

struct State {
  bool looked = false;   // the current map's table was looked for
  std::unordered_map<uint32_t, uint32_t> byRawcode; // object type -> material index
  std::unordered_multimap<uint64_t, Spot> byPlace;  // the map's doodads of those types, by whole units
  std::unordered_multimap<uint64_t, Spot> waterPlace; // those of water types (`shader = water`)
  MaterialsStatus status;
  uint32_t loggedTags = 0, loggedWater = 0;
} m;

uint64_t PlaceKey(long x, long y) {
  return (uint64_t(uint32_t(int32_t(x))) << 32) | uint32_t(int32_t(y));
}

// The listed doodad placed where the draw's world matrix puts the model.
const Spot* SpotOfDraw(IDirect3DDevice9* device, const std::unordered_multimap<uint64_t, Spot>& places = m.byPlace) {
  D3DMATRIX world = {};
  if (places.empty() || FAILED(device->GetTransform(D3DTS_WORLD, &world)))
    return nullptr;
  const float x = world._41, y = world._42, z = world._43;
  if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || std::fabs(x) > 1.0e6f || std::fabs(y) > 1.0e6f)
    return nullptr;
  const long cx = std::lround(x), cy = std::lround(y);
  const Spot* best = nullptr;
  for (long dx = -1; dx <= 1; ++dx)
    for (long dy = -1; dy <= 1; ++dy) {
      const auto range = places.equal_range(PlaceKey(cx + dx, cy + dy));
      for (auto it = range.first; it != range.second; ++it) {
        const Spot& s = it->second;
        if (std::fabs(s.x - x) > 0.5f || std::fabs(s.y - y) > 0.5f) continue;
        if (!best || std::fabs(s.z - z) < std::fabs(best->z - z)) best = &s;
      }
    }
  return best;
}

bool Disabled() {
  static const bool off = env::getEnvVar("WARVK_MATERIALS") == "0";
  return off;
}

fs::path Wide(const std::string& utf8) {
  if (utf8.empty()) return {};
  const int n = ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0);
  std::wstring w(size_t(n > 0 ? n : 0), L'\0');
  if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), w.data(), n);
  return fs::path(w);
}

std::string Extension(const std::string& archivePath) {
  const auto dot = archivePath.find_last_of('.');
  std::string ext = dot == archivePath.npos ? std::string() : archivePath.substr(dot);
  std::transform(ext.begin(), ext.end(), ext.begin(), [](char c) { return char(std::tolower(uint8_t(c))); });
  static constexpr const char* known[] = {".tga", ".png", ".jpg", ".jpeg", ".bmp", ".dds"};
  for (const char* k : known)
    if (ext == k) return ext;
  return {};
}

// The table of the map just started: images out of the map, manifest last.
void Load() {
  m.looked = true;
  m.loggedTags = m.loggedWater = 0;
  m.byRawcode.clear();
  m.byPlace.clear();
  m.waterPlace.clear();
  m.status.materials = m.status.images = 0;
  ++m.status.generation;
  auto& files = FileManager::get();
  std::vector<uint8_t> table;
  if (!files.isInitialized() || !files.readFile(mat::TablePath, table, false) || table.empty())
    return;
  std::vector<std::string> errors;
  std::vector<mat::DetailSet> detailSets;
  auto list = mat::ParseTable(std::string_view(reinterpret_cast<const char*>(table.data()), table.size()), &errors,
                              &detailSets);
  for (size_t i = 0; i < errors.size() && i < 8; ++i)
    Logger::warn(str::format("WarVK materials: ", mat::TablePath, " ", errors[i]));
  if (list.empty())
    return;
  const DiagStatus diag = DiagQuery();
  const fs::path root = Wide(diag.outputDirectory);
  if (root.empty()) {
    Logger::warn("WarVK materials: no folder the host reads; the map's materials stay off");
    return;
  }
  const fs::path base = root / L"Materials";
  const std::wstring name = std::to_wstring(::GetCurrentProcessId()) + L"_" + std::to_wstring(m.status.generation);
  std::error_code ec;
  fs::create_directories(base, ec);
  // Earlier maps' folders: the host copied their images when it first saw them.
  for (const auto& old : fs::directory_iterator(base, ec))
    if (old.is_directory(ec) && old.path().filename() != name) fs::remove_all(old.path(), ec);
  const fs::path folder = base / name;
  fs::create_directories(folder, ec);
  if (ec) {
    Logger::warn(str::format("WarVK materials: cannot create the folder: ", ec.message()));
    return;
  }
  std::unordered_map<std::string, std::string> copied; // archive path (lower case) -> file name
  const auto copy = [&](const std::string& archivePath) -> std::string {
    if (archivePath.empty()) return {};
    std::string key = archivePath;
    std::transform(key.begin(), key.end(), key.begin(), [](char c) { return char(std::tolower(uint8_t(c))); });
    if (const auto found = copied.find(key); found != copied.end()) return found->second;
    std::string file;
    const std::string ext = Extension(archivePath);
    std::vector<uint8_t> data;
    if (ext.empty()) {
      Logger::warn(str::format("WarVK materials: ", archivePath, ": not a TGA, PNG, JPEG, BMP or DDS image"));
    } else if (!files.readFile(archivePath, data, false) || data.empty()) {
      Logger::warn(str::format("WarVK materials: ", archivePath, " is not in the map"));
    } else {
      file = "t" + std::to_string(copied.size()) + ext;
      std::ofstream out(folder / file, std::ios::binary);
      out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
      if (!out) file.clear();
      else ++m.status.images;
    }
    copied.emplace(std::move(key), file);
    return file;
  };
  // Layered detail: a set is copied when a material first uses it.
  struct CopiedSet { std::string normal, orm, albedo; float scale; };
  std::vector<CopiedSet> setFiles;                       // by manifest set
  std::vector<int32_t> setOf(detailSets.size(), -2);     // table set -> manifest set; -1 none, -2 not yet
  std::string setLines, splatLines;
  const auto useSet = [&](int32_t s) -> int32_t {
    if (s < 0 || size_t(s) >= detailSets.size()) return -1;
    if (setOf[s] != -2) return setOf[s];
    const auto& d = detailSets[s];
    CopiedSet c{copy(d.normal), copy(d.orm), copy(d.albedo), d.scale};
    if (c.normal.empty() && c.orm.empty() && c.albedo.empty()) return setOf[s] = -1;
    setOf[s] = int32_t(setFiles.size());
    setLines += mat::DetailSetLine(uint32_t(setFiles.size()), c.normal, c.orm, c.albedo, c.scale);
    setFiles.push_back(std::move(c));
    return setOf[s];
  };
  std::string manifest;
  std::vector<std::pair<uint32_t, uint32_t>> types;
  std::vector<uint32_t> waterCodes;
  uint32_t layered = 0;
  for (const auto& material : list) {
    // Detail maps shared by several types are copied once (copy() remembers).
    const std::string normal = copy(material.normal), orm = copy(material.orm);
    std::string detailNormal, detailOrm, detailAlbedo, mask;
    mat::Params params = material.params;
    mat::SplatSets sets = {-1, -1, -1, -1};
    int32_t first = -1, named = 0;
    if (material.layered()) {
      for (uint32_t c = 0; c < mat::SplatLayers; ++c) {
        sets[c] = useSet(material.sets[c]);
        if (sets[c] >= 0 && first < 0) first = sets[c];
        named += sets[c] >= 0 ? 1 : 0;
      }
      if (named && !material.mask.empty()) mask = copy(material.mask);
      // The material line carries the first set: what a host without layered
      // detail shows, and the whole detail when there is no mask.
      if (first >= 0) {
        const auto& f = setFiles[size_t(first)];
        detailNormal = f.normal;
        detailOrm = f.orm;
        detailAlbedo = f.albedo;
        params.detailScale = f.scale;
      }
    } else {
      detailNormal = copy(material.detailNormal);
      detailOrm = copy(material.detailOrm);
      detailAlbedo = copy(material.detailAlbedo);
    }
    if (normal.empty() && orm.empty() && detailNormal.empty() && detailOrm.empty() && detailAlbedo.empty() &&
        !material.params.water)
      continue;
    const uint32_t index = uint32_t(types.size());
    manifest += mat::ManifestLine(index, normal, orm, detailNormal, detailOrm, detailAlbedo, params);
    if (!mask.empty()) {
      splatLines += mat::SplatLine(index, mask, sets);
      ++layered;
    } else if (named > 1) {
      Logger::warn(str::format("WarVK materials: the mask of a layered type is missing; it shows its first detail set"));
    }
    types.emplace_back(material.rawcode, index);
    if (material.params.water) waterCodes.push_back(material.rawcode);
  }
  manifest += setLines + splatLines;
  {
    std::ofstream out(folder / mat::ManifestName, std::ios::binary);
    out << manifest;
    if (!out) {
      Logger::warn("WarVK materials: cannot write the manifest");
      return;
    }
  }
  for (const auto& [code, index] : types)
    m.byRawcode.emplace(code, index);
  // The map's own doodads of those types: the game draws them without identity.
  std::vector<uint8_t> doodads;
  std::vector<mat::Placement> placed;
  if (files.readFile("war3map.doo", doodads, false) && !doodads.empty()) {
    std::vector<uint32_t> codes;
    for (const auto& [code, index] : types) codes.push_back(code);
    std::sort(codes.begin(), codes.end());
    if (!mat::ParsePlacements(std::string_view(reinterpret_cast<const char*>(doodads.data()), doodads.size()),
                              codes, placed))
      Logger::warn("WarVK materials: war3map.doo is not a doodad file this reads; placed doodads stay plain");
  }
  for (const auto& p : placed) {
    const Spot spot{p.x, p.y, p.z, p.rawcode, m.byRawcode[p.rawcode]};
    m.byPlace.emplace(PlaceKey(std::lround(p.x), std::lround(p.y)), spot);
    if (std::find(waterCodes.begin(), waterCodes.end(), p.rawcode) != waterCodes.end())
      m.waterPlace.emplace(PlaceKey(std::lround(p.x), std::lround(p.y)), spot);
  }
  m.status.materials = uint32_t(types.size());
  Logger::info(str::format("WarVK materials: ", m.status.materials, " object types (", layered, " layered, ",
                           setFiles.size(), " detail sets), ", m.status.images,
                           " images, ", m.byPlace.size(), " placed doodads, ", m.waterPlace.size(),
                           " of water types, generation ", m.status.generation));
}

// The object type behind the draw, by the shadow casters' rule
// (war3_proxy_casters.cpp): the semantic bridge, then the batch's object.
uint32_t RawcodeOfDraw(int stage, Category category) {
  const War3TlsShadowSemanticState& semantic = War3RenderState::GetTlsShadowSemanticState();
  const bool terrainDoodad = category == Category::Terrain && stage == 10;
  const render::RenderObjectInfo* current = terrainDoodad ? nullptr : render::GetCurrentBatchObject();
  uint32_t batchHandle = War3RenderState::GetTlsBatchHandle();
  if (batchHandle == 0u && current != nullptr) batchHandle = current->jHandle;
  if (batchHandle == 0u) batchHandle = semantic.jHandle;
  if (batchHandle != 0u) {
    const uint32_t id = batchHandle & 0x0FFFFFu;
    batchHandle = id ? (0x100000u | id) : 0u;
  }
  const render::RenderObjectInfo* registered = current;
  if ((registered == nullptr || registered->rawcode == 0u) && batchHandle != 0u) {
    if (const auto* found = render::RenderObjectRegistry::instance().findByHandle(batchHandle))
      registered = found;
  }
  return semantic.rawcode != 0u ? semantic.rawcode : registered != nullptr ? registered->rawcode : 0u;
}

} // namespace

HRESULT MaterialsDraw(IDirect3DDevice9* device, const WarVKD3D9DrawFacts& facts) {
  (void)facts;
  if (Disabled())
    return S_FALSE;
  if (!g_war3_runtime_activated.load(std::memory_order_relaxed)) {
    m.looked = false; // the next map looks again
    return S_FALSE;
  }
  if (!m.looked)
    Load();
  const int stage = War3RenderState::GetStage();
  const Category category = War3RenderState::GetStageCategory();
  if (m.byRawcode.empty() || War3RenderState::CurrentLayer() == War3RenderLayer::UI || category == Category::UI)
    return S_FALSE;
  if (category != Category::Terrain && category != Category::WorldObject) {
    // A water type's mesh blends, so the game draws it in a later stage
    // (translucent geosets): only its own placements are looked up there.
    const Spot* lake = SpotOfDraw(device, m.waterPlace);
    if (lake == nullptr)
      return S_FALSE;
    const auto tag = mat::Tag(m.status.generation, lake->material);
    const HRESULT hr = AnnotateNextDraw(mat::DrawTagSchema, tag.data(), sizeof(tag));
    if (SUCCEEDED(hr)) {
      ++m.status.tagged;
      if (m.loggedWater < 4u) {
        ++m.loggedWater;
        const uint32_t code = lake->rawcode;
        char text[5] = {char(code >> 24), char(code >> 16), char(code >> 8), char(code), 0};
        Logger::info(str::format("WarVK materials: tagged water ", text, " stage=", stage,
                                 " category=", uint32_t(category), " material ", lake->material));
      }
    }
    return hr;
  }
  // The map's doodads are drawn inside the terrain's scope, at stage 10: they
  // are models, not ground (the casters' rule, war3_proxy_casters.cpp).
  const bool terrainDoodad = category == Category::Terrain && stage == 10;
  if ((category == Category::Terrain && stage == 1) || (War3RenderState::IsTerrainRendering() && !terrainDoodad) ||
      War3RenderState::IsWaterRendering())
    return S_FALSE;
  uint32_t code = RawcodeOfDraw(stage, category);
  uint32_t material = mat::MaxMaterials;
  const Spot* spot = nullptr;
  if (code) {
    if (const auto found = m.byRawcode.find(code); found != m.byRawcode.end()) material = found->second;
  }
  // No type, or one left over from another object: where the model is drawn.
  if (material >= mat::MaxMaterials && (spot = SpotOfDraw(device)) != nullptr) {
    code = spot->rawcode;
    material = spot->material;
  }
  if (material >= mat::MaxMaterials)
    return S_FALSE;
  const auto tag = mat::Tag(m.status.generation, material);
  const HRESULT hr = AnnotateNextDraw(mat::DrawTagSchema, tag.data(), sizeof(tag));
  if (SUCCEEDED(hr)) {
    ++m.status.tagged;
    const bool water = m.loggedWater < 4u && m.waterPlace.size() &&
        std::any_of(m.waterPlace.begin(), m.waterPlace.end(), [&](const auto& p) { return p.second.material == material; });
    if (water) {
      ++m.loggedWater;
      Logger::info(str::format("WarVK materials: tagged water by type or place, stage=", stage,
                               " category=", uint32_t(category), " material ", material));
    }
    if (m.loggedTags < 6u) {
      ++m.loggedTags;
      char text[5] = {char(code >> 24), char(code >> 16), char(code >> 8), char(code), 0};
      D3DMATRIX world = {};
      if (spot) device->GetTransform(D3DTS_WORLD, &world);
      Logger::info(str::format("WarVK materials: tagged ", text, " stage=", stage, " category=", uint32_t(category),
                               " material ", material, spot ? " by place, height off " : " by type",
                               spot ? std::to_string(world._43 - spot->z) : std::string()));
    }
  }
  return hr;
}

const MaterialsStatus& MaterialsCurrentStatus() { return m.status; }

} // namespace dxvk::war3::proxy
