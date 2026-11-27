#include "surface_materials.h"
#include "nextgen/wic_image_io.h"
#include "../../../src/d3d9/war3/effects/war3_surface_materials.h"
#include "../../../src/d3d9/war3/platform/war3_proxy_diag_block.h"
#include "../../../src/dxvk/dxvk_shader_spirv.h"
#include <war3_surface_material_vert.h>
#include <war3_surface_material.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace warvk::host::dxvkcore {
using namespace dxvk;
namespace mat = dxvk::war3::materials;
namespace fs = std::filesystem;
namespace {
constexpr uint32_t UniformSlot = 40, NormalSlot = 41, OrmSlot = 42;
using Clock = std::chrono::steady_clock;
double Ms(Clock::time_point since) {
  return std::chrono::duration<double, std::milli>(Clock::now() - since).count();
}

// Both stages run the stock fixed-function body: inherit its descriptor
// arrays, sampler heap and push data, then describe the material's slots.
class MaterialShader final : public DxvkSpirvShader {
public:
  MaterialShader(const Rc<DxvkShader>& stock, const DxvkSpirvShaderCreateInfo& info, SpirvCodeBuffer code)
  : DxvkSpirvShader(info, std::move(code)), m_layout(stock->getLayout()) {
    m_layout.addLayout(DxvkSpirvShader::getLayout());
  }
  DxvkPipelineLayoutBuilder getLayout() override { return m_layout; }
private:
  DxvkPipelineLayoutBuilder m_layout;
};

template<size_t N>
Rc<DxvkShader> createShader(const Rc<DxvkDevice>& device, const Rc<DxvkShader>& stock,
                            const uint32_t (&code)[N], bool pixel) {
  std::array<DxvkBindingInfo, 3> bindings{};
  auto& uniform = bindings[0];
  uniform.binding = uniform.resourceIndex = UniformSlot;
  uniform.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  uniform.access = VK_ACCESS_UNIFORM_READ_BIT;
  uniform.flags.set(DxvkDescriptorFlag::UniformBuffer);
  for (uint32_t i = 1; i < bindings.size(); ++i) {
    auto& image = bindings[i];
    image.binding = image.resourceIndex = UniformSlot + i;
    image.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    image.viewType = VK_IMAGE_VIEW_TYPE_2D;
    image.access = VK_ACCESS_SHADER_READ_BIT;
  }
  DxvkSpirvShaderCreateInfo info;
  info.bindings = bindings.data();
  info.bindingCount = pixel ? uint32_t(bindings.size()) : 0u;
  info.flatShadingInputs = stock->getShaderMetadata().flatShadingInputs;
  info.debugName = pixel ? "War3 surface material FS" : "War3 surface material VS";
  Rc<DxvkShader> shader = new MaterialShader(stock, info, SpirvCodeBuffer(N, code));
  device->registerShader(shader);
  return shader;
}

// The game's evidence folder, from the diagnostics block it shares with us.
fs::path EvidenceFolder(DWORD pid) {
  wchar_t name[64];
  diag::BlockName(name, 64, pid);
  HANDLE mapping = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, name);
  if (!mapping) return {};
  auto* block = diag::MapCompatibleBlock(mapping, pid);
  CloseHandle(mapping);
  if (!block) return {};
  std::wstring folder(block->outputDirectory, wcsnlen(block->outputDirectory, diag::PathChars));
  UnmapViewOfFile(block);
  return fs::path(folder);
}

bool LoadImage(const fs::path& path, SurfaceMaterials::Image& out, std::string& error) {
  std::ifstream in(path, std::ios::binary);
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (bytes.empty()) { error = "cannot read " + path.filename().string(); return false; }
  auto ext = path.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), [](char c) { return char(std::tolower(uint8_t(c))); });
  if (ext == ".tga") {
    if (!DecodeTga(bytes, out)) { error = path.filename().string() + ": not a 24/32-bit TGA"; return false; }
    return true;
  }
  try {
    auto px = warvk::cinema::decodeImage(bytes);
    out.width = px.width;
    out.height = px.height;
    out.bgra = std::move(px.bgra);
    return true;
  } catch (const std::exception& e) {
    error = path.filename().string() + ": " + e.what();
    return false;
  }
}

float ViewSetting() {
  const char* v = std::getenv("WARVK_MATERIALS_VIEW");
  const int n = v ? std::atoi(v) : 0;
  return float(n >= 0 && n <= 5 ? n : 0);
}

SurfaceMaterials::Batch Decode(fs::path folder) {
  SurfaceMaterials::Batch batch;
  const auto begin = Clock::now();
  std::ifstream in(folder / mat::ManifestName, std::ios::binary);
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const auto entries = mat::ParseManifest(text);
  if (entries.empty()) { batch.error = "no materials in " + (folder / mat::ManifestName).string(); return batch; }
  const float view = ViewSetting();
  for (const auto& e : entries) {
    SurfaceMaterials::Decoded d;
    d.index = e.index;
    std::string error;
    if (!e.normal.empty() && !LoadImage(folder / e.normal, d.normal, error)) batch.error += error + "; ";
    if (!e.orm.empty() && !LoadImage(folder / e.orm, d.orm, error)) batch.error += error + "; ";
    const auto& p = e.params;
    const float c[12] = {p.normalScale, p.ySign, p.roughness, p.metallic,
                         p.occlusion, p.specular, d.normal.width ? 1.0f : 0.0f, d.orm.width ? 1.0f : 0.0f,
                         view, 0, 0, 0};
    std::copy(std::begin(c), std::end(c), d.constants);
    if (d.normal.width || d.orm.width) batch.materials.push_back(std::move(d));
  }
  batch.decodeMs = Ms(begin);
  return batch;
}

Rc<DxvkImageView> Texture(const Rc<DxvkDevice>& device, const Rc<DxvkContext>& ctx, const SurfaceMaterials::Image& px) {
  uint32_t levels = 1;
  while ((std::max(px.width, px.height) >> levels) > 0) ++levels;
  DxvkBufferCreateInfo b;
  b.size = px.bgra.size();
  b.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  b.stages = VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_HOST_BIT;
  b.access = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_HOST_WRITE_BIT;
  b.debugName = "War3 surface material staging";
  auto staging = device->createBuffer(b, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  std::memcpy(staging->mapPtr(0), px.bgra.data(), px.bgra.size());
  DxvkImageCreateInfo i;
  i.type = VK_IMAGE_TYPE_2D;
  i.extent = {px.width, px.height, 1};
  i.format = VK_FORMAT_B8G8R8A8_UNORM;
  i.sampleCount = VK_SAMPLE_COUNT_1_BIT;
  i.numLayers = 1;
  i.mipLevels = levels;
  i.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
  i.stages = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  i.access = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT |
             VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
  i.layout = VK_IMAGE_LAYOUT_GENERAL;
  i.debugName = "War3 surface material";
  auto image = device->createImage(i, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  DxvkImageViewKey k;
  k.format = i.format;
  k.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
  k.mipCount = levels;
  k.layerCount = 1;
  k.layout = i.layout;
  k.viewType = VK_IMAGE_VIEW_TYPE_2D;
  k.aspects = VK_IMAGE_ASPECT_COLOR_BIT;
  auto view = image->createView(k);
  ctx->initImage(image, VK_IMAGE_LAYOUT_UNDEFINED);
  ctx->copyBufferToImage(image, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {}, {px.width, px.height, 1},
                         staging, 0, 0, 0, VK_FORMAT_B8G8R8A8_UNORM);
  if (levels > 1) ctx->generateMipmaps(view, VK_FILTER_LINEAR);
  return view;
}
} // namespace

bool DecodeTga(const std::vector<uint8_t>& f, SurfaceMaterials::Image& out) {
  if (f.size() < 18) return false;
  const uint8_t idLength = f[0], colorMap = f[1], type = f[2], bpp = f[16], descriptor = f[17];
  const uint32_t w = f[12] | (f[13] << 8), h = f[14] | (f[15] << 8);
  if (colorMap || (type != 2 && type != 10) || (bpp != 24 && bpp != 32) || !w || !h || w > 8192 || h > 8192)
    return false;
  const uint32_t bytes = bpp / 8;
  size_t at = 18 + idLength;
  std::vector<uint8_t> px(size_t(w) * h * 4);
  size_t written = 0;
  const auto put = [&](const uint8_t* s) {
    uint8_t* d = px.data() + written * 4;
    d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = bytes == 4 ? s[3] : 255;
    ++written;
  };
  const size_t total = size_t(w) * h;
  while (written < total) {
    if (type == 2) {
      if (at + bytes > f.size()) return false;
      put(&f[at]); at += bytes;
      continue;
    }
    if (at >= f.size()) return false;
    const uint8_t head = f[at++];
    const uint32_t count = (head & 0x7f) + 1u;
    if (written + count > total) return false;
    if (head & 0x80) {
      if (at + bytes > f.size()) return false;
      for (uint32_t k = 0; k < count; ++k) put(&f[at]);
      at += bytes;
    } else {
      if (at + size_t(count) * bytes > f.size()) return false;
      for (uint32_t k = 0; k < count; ++k) { put(&f[at]); at += bytes; }
    }
  }
  // Rows start at the bottom unless the descriptor says top.
  if (!(descriptor & 0x20)) {
    for (uint32_t y = 0; y < h / 2; ++y)
      std::swap_ranges(px.begin() + size_t(y) * w * 4, px.begin() + size_t(y + 1) * w * 4,
                       px.begin() + size_t(h - 1 - y) * w * 4);
  }
  out.width = w;
  out.height = h;
  out.bgra = std::move(px);
  return true;
}

SurfaceMaterials::~SurfaceMaterials() {
  if (m_pending.valid()) m_pending.wait();
  report();
}

void SurfaceMaterials::upload(const Rc<DxvkDevice>& device, const Rc<DxvkContext>& ctx, Batch& batch) {
  const auto begin = Clock::now();
  m_entries.clear();
  m_stats.materials = m_stats.images = 0;
  for (auto& d : batch.materials) {
    if (d.index >= mat::MaxMaterials) continue;
    if (m_entries.size() <= d.index) m_entries.resize(d.index + 1);
    auto& e = m_entries[d.index];
    try {
      if (d.normal.width) { e.normal = Texture(device, ctx, d.normal); ++m_stats.images; }
      if (d.orm.width) { e.orm = Texture(device, ctx, d.orm); ++m_stats.images; }
      DxvkBufferCreateInfo info;
      info.size = sizeof(d.constants);
      info.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
      info.stages = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_HOST_BIT;
      info.access = VK_ACCESS_UNIFORM_READ_BIT | VK_ACCESS_HOST_WRITE_BIT;
      info.debugName = "War3 surface material constants";
      e.constants = device->createBuffer(info, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
      std::memcpy(e.constants->mapPtr(0), d.constants, sizeof(d.constants));
      e.valid = e.normal != nullptr || e.orm != nullptr;
      m_stats.materials += e.valid ? 1u : 0u;
    } catch (const std::exception& error) {
      e = {};
      std::fprintf(stderr, "surface_materials upload failed: material %u: %s\n", d.index, error.what());
    }
  }
  m_stats.uploadMs += Ms(begin);
  m_stats.decodeMs += batch.decodeMs;
  std::fprintf(stderr, "surface_materials generation=%u materials=%u images=%u decode_ms=%.1f upload_ms=%.1f%s%s\n",
      m_generation, m_stats.materials, m_stats.images, batch.decodeMs, Ms(begin),
      batch.error.empty() ? "" : " errors=", batch.error.c_str());
}

bool SurfaceMaterials::bind(const Rc<DxvkDevice>& device, const Rc<DxvkContext>& ctx, DWORD gamePid,
    uint64_t tag, const Rc<DxvkShader>& stockVS, const Rc<DxvkShader>& stockFS) {
  const uint32_t generation = uint32_t(tag >> 32), index = uint32_t(tag);
  if (generation != m_generation) {
    // A new map: its folder replaces the last one's.
    if (m_pending.valid()) m_pending.wait();
    m_generation = generation;
    m_ready = false;
    m_entries.clear();
    const fs::path root = EvidenceFolder(gamePid);
    ++m_stats.loads;
    if (root.empty()) {
      ++m_stats.failedLoads;
      std::fprintf(stderr, "surface_materials generation=%u: no diagnostics block\n", generation);
      m_ready = true;
    } else {
      const fs::path folder = root / L"Materials" / (std::to_wstring(gamePid) + L"_" + std::to_wstring(generation));
      m_pending = std::async(std::launch::async, Decode, folder);
    }
  }
  if (!m_ready) {
    if (m_pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
      ++m_stats.waiting;
      return false;
    }
    auto batch = m_pending.get();
    m_ready = true;
    if (batch.materials.empty()) ++m_stats.failedLoads;
    upload(device, ctx, batch);
  }
  if (index >= m_entries.size() || !m_entries[index].valid) { ++m_stats.refused; return false; }
  try {
    if (!m_vs) m_vs = createShader(device, stockVS, war3_surface_material_vert, false);
    if (!m_fs) m_fs = createShader(device, stockFS, war3_surface_material, true);
  } catch (const std::exception&) {
    ++m_stats.refused;
    return false;
  }
  const auto& e = m_entries[index];
  ctx->bindUniformBuffer(VK_SHADER_STAGE_FRAGMENT_BIT, UniformSlot, DxvkBufferSlice(e.constants));
  ctx->bindResourceImageView(VK_SHADER_STAGE_FRAGMENT_BIT, NormalSlot, Rc<DxvkImageView>(e.normal ? e.normal : e.orm));
  ctx->bindResourceImageView(VK_SHADER_STAGE_FRAGMENT_BIT, OrmSlot, Rc<DxvkImageView>(e.orm ? e.orm : e.normal));
  ctx->bindShader<VK_SHADER_STAGE_VERTEX_BIT>(Rc<DxvkShader>(m_vs));
  ctx->bindShader<VK_SHADER_STAGE_FRAGMENT_BIT>(Rc<DxvkShader>(m_fs));
  if (!(++m_stats.draws % 20000)) report();
  return true;
}

void SurfaceMaterials::report() {
  if (m_stats.draws == m_reported && !m_stats.refused) return;
  m_reported = m_stats.draws;
  std::fprintf(stderr, "surface_materials draws=%llu refused=%llu waiting=%llu loads=%llu failed=%llu materials=%u images=%u\n",
      (unsigned long long)m_stats.draws, (unsigned long long)m_stats.refused, (unsigned long long)m_stats.waiting,
      (unsigned long long)m_stats.loads, (unsigned long long)m_stats.failedLoads, m_stats.materials, m_stats.images);
}

}
