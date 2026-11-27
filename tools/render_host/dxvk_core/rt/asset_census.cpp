#include "../nextgen/scene_assets.h"
#include <algorithm>
#include <array>
#include <iomanip>
#include <iostream>

// No device, host connection or GPU pass. Read the same decoded objects that
// GltfScenePass::upload consumes, including the loader's selected node graph.
using namespace warvk::cinema;
using Counts = std::map<std::string, uint64_t>;
static Counts census(const fs::path& path) {
  Config config;
  config.scenePath = path;
  config.scene = readJson(path);
  Counts out;
  for (const auto* key : {"assets","source_primitives","source_vertices","source_triangles",
       "placements","placed_vertices","placed_triangles","mask_placements","mask_triangles",
       "opaque_triangles","blend_triangles","wind_placements","legacy_placements","legacy_triangles",
       "image_entries","mesh_bytes","texture_base_bytes","texture_mipped_bytes"})
    out[key] = 0;
  for (const auto& asset : loadScene(config)) {
    ++out["assets"];
    const auto& model = asset.model;
    const auto cutout = cutoutImages(model);
    for (size_t i = 0; i < model.images.size(); ++i) {
      const auto& img = model.images[i];
      ++out["image_entries"];
      out["texture_base_bytes"] += img.bgra.size();
      uint32_t w = img.width, h = img.height;
      for (auto n = textureLevels(w,h,!cutout[i]); n; --n) {
        out["texture_mipped_bytes"] += uint64_t(w)*h*4;
        w = std::max(1u,w/2); h = std::max(1u,h/2);
      }
    }
    for (const auto& p : model.primitives) {
      ++out["source_primitives"];
      out["source_vertices"] += p.vertices.size();
      out["source_triangles"] += p.indices.size()/3;
      out["mesh_bytes"] += p.vertices.size()*sizeof(Vertex) + p.indices.size()*sizeof(uint32_t);
    }
    for (const auto& part : model.parts) {
      const auto& prim = model.primitives.at(part.primitive);
      const auto count = asset.placements.size(), tris = prim.indices.size()/3 * count;
      const auto alpha = prim.material.alpha;
      out["placements"] += count;
      out["placed_vertices"] += count*prim.vertices.size();
      out["placed_triangles"] += tris;
      out[alpha == Material::Mask ? "mask_triangles" :
          alpha == Material::Blend ? "blend_triangles" : "opaque_triangles"] += tris;
      if (alpha == Material::Mask) out["mask_placements"] += count;
      if (asset.castShadow && alpha != Material::Blend) {
        out["legacy_triangles"] += tris;
        out["legacy_placements"] += count;
      }
      for (const auto& pose : asset.placements)
        out["wind_placements"] += pose.tintAndWind.w != 0;
    }
  }
  return out;
}

int wmain(int argc, wchar_t** argv) {
  try {
    if (argc < 2) throw std::runtime_error("usage: warvk-rt-asset-census manifest.json [...]");
    std::vector<Counts> rows;
    std::vector<std::string> names;
    for (int i=1; i<argc; ++i) {
      const fs::path path(argv[i]);
      names.push_back(path.filename().u8string());
      rows.push_back(census(path));
    }
    std::cerr << std::left << std::setw(25) << "metric";
    for (const auto& name : names) std::cerr << std::setw(25) << name;
    std::cerr << '\n';
    for (const auto& [key,value] : rows.front()) {
      std::cerr << std::setw(25) << key;
      for (const auto& row : rows) std::cerr << std::setw(25) << row.at(key);
      std::cerr << '\n';
    }
    // Paths are supplied by the caller. Row order is argument order.
    std::cout << "{\"version\":1,\"scenes\":[";
    for (size_t i=0; i<rows.size(); ++i) {
      if (i) std::cout << ',';
      std::cout << "{\"argument\":" << i+1;
      for (const auto& [key,value] : rows[i]) std::cout << ",\"" << key << "\":" << value;
      std::cout << '}';
    }
    std::cout << "]}\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
