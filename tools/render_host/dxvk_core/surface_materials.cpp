#include "surface_materials.h"
#include "nextgen/wic_image_io.h"
#include "../../../src/d3d9/war3/effects/war3_surface_materials.h"
#include "../../../src/d3d9/war3/platform/war3_proxy_diag_block.h"
#include "../../../src/dxvk/dxvk_shader_spirv.h"
#include <war3_surface_material_vert.h>
#include <war3_surface_material.h>
#include <war3_surface_material_splat.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unordered_map>

namespace warvk::host::dxvkcore {
using namespace dxvk;
namespace mat = dxvk::war3::materials;
namespace fs = std::filesystem;
namespace {
// Uniform, then the type's normal and ORM maps, then the detail normal, ORM and colour maps
// (a layered material: of its mask's red channel), then a layered material's mask and the
// detail maps of its green, blue and alpha channels.
constexpr uint32_t UniformSlot = 40;
constexpr uint32_t PlainSlots = SurfaceMaterials::PlainSlots, LayeredSlots = SurfaceMaterials::LayeredSlots;
constexpr uint32_t MaskSlot = 5;
// Where each mask channel's normal, ORM and colour maps go.
constexpr uint32_t ChannelSlot[4] = {2, 6, 9, 12};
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
                            const uint32_t (&code)[N], bool pixel, uint32_t imageSlots = PlainSlots) {
  std::vector<DxvkBindingInfo> bindings(1 + imageSlots);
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
  info.debugName = !pixel ? "War3 surface material VS"
                 : imageSlots > PlainSlots ? "War3 layered surface material FS" : "War3 surface material FS";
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
  } else {
    try {
      auto px = warvk::cinema::decodeImage(bytes);
      out.width = px.width;
      out.height = px.height;
      out.bgra = std::move(px.bgra);
    } catch (const std::exception& e) {
      error = path.filename().string() + ": " + e.what();
      return false;
    }
  }
  if (!out.width || !out.height || out.width > 8192 || out.height > 8192 ||
      out.bgra.size() != size_t(out.width) * out.height * 4) {
    error = path.filename().string() + ": unsupported size";
    return false;
  }
  return true;
}

float ViewSetting() {
  const char* v = std::getenv("WARVK_MATERIALS_VIEW");
  const int n = v ? std::atoi(v) : 0;
  return float(n >= 0 && n <= 6 ? n : 0);
}

float HemiSetting() {
  const char* v = std::getenv("WARVK_MATERIALS_HEMI");
  const float k = v ? float(std::atof(v)) : 1.0f;
  return std::isfinite(k) ? std::clamp(k, 0.0f, 2.0f) : 1.0f;
}

// A colour's brightness (Rec. 709 weights on the stored values).
uint8_t Brightness(const uint8_t* bgra) {
  return uint8_t((19u * bgra[0] + 183u * bgra[1] + 54u * bgra[2] + 128u) >> 8);
}

// One mip level down: a 2x2 box (an odd edge repeats its last texel). Normal
// maps average the vectors and keep them unit length.
SurfaceMaterials::Image Downsample(const SurfaceMaterials::Image& src, SurfaceMaterials::Use use) {
  SurfaceMaterials::Image dst;
  dst.width = std::max(1u, src.width / 2);
  dst.height = std::max(1u, src.height / 2);
  dst.bgra.resize(size_t(dst.width) * dst.height * 4);
  for (uint32_t y = 0; y < dst.height; ++y)
    for (uint32_t x = 0; x < dst.width; ++x) {
      const uint32_t xs[2] = {std::min(2 * x, src.width - 1), std::min(2 * x + 1, src.width - 1)};
      const uint32_t ys[2] = {std::min(2 * y, src.height - 1), std::min(2 * y + 1, src.height - 1)};
      float sum[4] = {};
      for (uint32_t j = 0; j < 2; ++j)
        for (uint32_t i = 0; i < 2; ++i) {
          const uint8_t* p = &src.bgra[(size_t(ys[j]) * src.width + xs[i]) * 4];
          for (int c = 0; c < 4; ++c)
            sum[c] += use == SurfaceMaterials::Use::Normal && c < 3 ? p[c] / 127.5f - 1.0f : float(p[c]);
        }
      uint8_t* d = &dst.bgra[(size_t(y) * dst.width + x) * 4];
      if (use == SurfaceMaterials::Use::Normal) {
        const float len = std::sqrt(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);
        for (int c = 0; c < 3; ++c) {
          const float v = len > 1e-6f ? sum[c] / len : (c == 0 ? 1.0f : 0.0f);
          d[c] = uint8_t(std::clamp(std::lround((v + 1.0f) * 127.5f), 0l, 255l));
        }
        d[3] = uint8_t(std::lround(sum[3] / 4.0f));
      } else {
        for (int c = 0; c < 4; ++c) d[c] = uint8_t(std::lround(sum[c] / 4.0f));
      }
    }
  return dst;
}
} // namespace

void EncodeBc4(const uint8_t v[16], uint8_t out[8]) {
  uint8_t lo = 255, hi = 0;
  for (int i = 0; i < 16; ++i) { lo = std::min(lo, v[i]); hi = std::max(hi, v[i]); }
  // r0 > r1: eight steps from r0 (index 0) to r1 (index 1), 2..7 in between.
  out[0] = hi;
  out[1] = lo;
  uint64_t bits = 0;
  if (hi > lo) {
    const int range = hi - lo;
    for (int i = 0; i < 16; ++i) {
      const int s = ((v[i] - lo) * 7 + range / 2) / range; // steps above r1
      const int index = s == 7 ? 0 : s == 0 ? 1 : 8 - s;
      bits |= uint64_t(index) << (3 * i);
    }
  }
  for (int i = 0; i < 6; ++i) out[2 + i] = uint8_t(bits >> (8 * i));
}

void DecodeBc4(const uint8_t b[8], uint8_t v[16]) {
  const int r0 = b[0], r1 = b[1];
  int palette[8] = {r0, r1};
  if (r0 > r1) {
    for (int i = 1; i <= 6; ++i) palette[1 + i] = ((7 - i) * r0 + i * r1 + 3) / 7;
  } else {
    for (int i = 1; i <= 4; ++i) palette[1 + i] = ((5 - i) * r0 + i * r1 + 2) / 5;
    palette[6] = 0;
    palette[7] = 255;
  }
  uint64_t bits = 0;
  for (int i = 0; i < 6; ++i) bits |= uint64_t(b[2 + i]) << (8 * i);
  for (int i = 0; i < 16; ++i) v[i] = uint8_t(palette[(bits >> (3 * i)) & 7]);
}

SurfaceMaterials::Prepared PrepareImage(const SurfaceMaterials::Image& image, SurfaceMaterials::Use use) {
  SurfaceMaterials::Prepared out;
  out.width = image.width;
  out.height = image.height;
  // Two channels carry everything: a normal's z follows from x and y, and
  // an ORM map without metal has nothing in blue.
  // JPEG noise leaves a few small values in an empty blue channel: no metal
  // means fewer than one texel in a thousand above 24.
  if (use == SurfaceMaterials::Use::Albedo) {
    // The brightness alone, one BC4 block per 4x4 texels.
    SurfaceMaterials::Image level = image;
    for (size_t i = 0; i < level.bgra.size(); i += 4)
      level.bgra[i] = level.bgra[i + 1] = level.bgra[i + 2] = Brightness(&level.bgra[i]);
    out.format = VK_FORMAT_BC4_UNORM_BLOCK;
    for (;;) {
      out.offsets.push_back(out.data.size());
      ++out.levels;
      const uint32_t bw = (level.width + 3) / 4, bh = (level.height + 3) / 4;
      const size_t at = out.data.size();
      out.data.resize(at + size_t(bw) * bh * 8);
      uint8_t* block = &out.data[at];
      for (uint32_t by = 0; by < bh; ++by)
        for (uint32_t bx = 0; bx < bw; ++bx, block += 8) {
          uint8_t value[16];
          for (uint32_t j = 0; j < 4; ++j)
            for (uint32_t i = 0; i < 4; ++i) {
              const uint32_t x = std::min(bx * 4 + i, level.width - 1), y = std::min(by * 4 + j, level.height - 1);
              value[j * 4 + i] = level.bgra[(size_t(y) * level.width + x) * 4 + 2];
            }
          EncodeBc4(value, block);
        }
      if (level.width == 1 && level.height == 1) break;
      level = Downsample(level, use);
    }
    return out;
  }
  // A weight mask keeps all four channels as they are.
  bool bc5 = use == SurfaceMaterials::Use::Normal;
  if (use == SurfaceMaterials::Use::Orm) {
    size_t metal = 0;
    for (size_t i = 0; i < image.bgra.size(); i += 4) metal += image.bgra[i] > 24 ? 1u : 0u;
    bc5 = metal * 1000 < image.bgra.size() / 4;
  }
  out.format = bc5 ? VK_FORMAT_BC5_UNORM_BLOCK : VK_FORMAT_B8G8R8A8_UNORM;
  SurfaceMaterials::Image level = image;
  for (;;) {
    out.offsets.push_back(out.data.size());
    ++out.levels;
    if (!bc5) {
      out.data.insert(out.data.end(), level.bgra.begin(), level.bgra.end());
    } else {
      const uint32_t bw = (level.width + 3) / 4, bh = (level.height + 3) / 4;
      const size_t at = out.data.size();
      out.data.resize(at + size_t(bw) * bh * 16);
      uint8_t* block = &out.data[at];
      for (uint32_t by = 0; by < bh; ++by)
        for (uint32_t bx = 0; bx < bw; ++bx, block += 16) {
          uint8_t red[16], green[16];
          for (uint32_t j = 0; j < 4; ++j)
            for (uint32_t i = 0; i < 4; ++i) {
              const uint32_t x = std::min(bx * 4 + i, level.width - 1), y = std::min(by * 4 + j, level.height - 1);
              const uint8_t* p = &level.bgra[(size_t(y) * level.width + x) * 4];
              red[j * 4 + i] = p[2];
              green[j * 4 + i] = p[1];
            }
          EncodeBc4(red, block);
          EncodeBc4(green, block + 8);
        }
    }
    if (level.width == 1 && level.height == 1) break;
    level = Downsample(level, use);
  }
  return out;
}

namespace {
SurfaceMaterials::Batch Decode(fs::path folder) {
  SurfaceMaterials::Batch batch;
  const auto begin = Clock::now();
  std::ifstream in(folder / mat::ManifestName, std::ios::binary);
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const auto entries = mat::ParseManifest(text);
  if (entries.empty()) { batch.error = "no materials in " + (folder / mat::ManifestName).string(); return batch; }
  const float view = ViewSetting(), hemi = HemiSetting();
  std::unordered_map<std::string, uint32_t> loaded; // file and use -> image
  std::vector<std::array<float, 2>> means;           // by image: mean red and green (colour maps: brightness), 0..1
  const auto load = [&](const std::string& file, SurfaceMaterials::Use use) -> uint32_t {
    if (file.empty()) return SurfaceMaterials::NoImage;
    const std::string key = file + (use == SurfaceMaterials::Use::Normal ? "|n"
                                  : use == SurfaceMaterials::Use::Orm  ? "|o"
                                  : use == SurfaceMaterials::Use::Mask ? "|m" : "|a");
    if (const auto found = loaded.find(key); found != loaded.end()) return found->second;
    SurfaceMaterials::Image image;
    std::string error;
    uint32_t index = SurfaceMaterials::NoImage;
    if (LoadImage(folder / file, image, error)) {
      if (use == SurfaceMaterials::Use::Mask) mat::ClearOpaqueMaskAlpha(image.bgra.data(), image.bgra.size() / 4);
      index = uint32_t(batch.images.size());
      double red = 0.0, green = 0.0;
      if (use == SurfaceMaterials::Use::Albedo)
        for (size_t i = 0; i < image.bgra.size(); i += 4) red += Brightness(&image.bgra[i]);
      else
        for (size_t i = 0; i < image.bgra.size(); i += 4) { red += image.bgra[i + 2]; green += image.bgra[i + 1]; }
      const double count = 255.0 * double(image.bgra.size() / 4);
      means.push_back({float(red / count), float(green / count)});
      batch.images.push_back(PrepareImage(image, use));
    } else {
      batch.error += error + "; ";
    }
    loaded.emplace(key, index);
    return index;
  };
  const auto sets = mat::ParseManifestSets(text);
  const auto findSet = [&](int32_t index) -> const mat::ManifestSet* {
    for (const auto& s : sets) if (index >= 0 && s.index == uint32_t(index)) return &s;
    return nullptr;
  };
  const auto has = [](uint32_t image) { return image != SurfaceMaterials::NoImage ? 1.0f : 0.0f; };
  // A detail ORM map is any glTF ORM map: what it adds is its variation
  // around its own mean, so the type's own occlusion and roughness stay.
  const auto ormMean = [&](uint32_t image) {
    return image != SurfaceMaterials::NoImage ? means[image] : std::array<float, 2>{1.0f, 0.5f};
  };
  // A detail colour map likewise: its brightness around its own mean.
  const auto brightMean = [&](uint32_t image) {
    return image != SurfaceMaterials::NoImage ? means[image][0] : 0.5f;
  };
  std::vector<bool> setUsed(sets.size(), false);
  for (const auto& e : entries) {
    SurfaceMaterials::Decoded d;
    auto* im = d.images;
    d.index = e.index;
    im[0] = load(e.normal, SurfaceMaterials::Use::Normal);
    im[1] = load(e.orm, SurfaceMaterials::Use::Orm);
    im[2] = load(e.detailNormal, SurfaceMaterials::Use::Normal);
    im[3] = load(e.detailOrm, SurfaceMaterials::Use::Orm);
    im[4] = load(e.detailAlbedo, SurfaceMaterials::Use::Albedo);
    const auto& p = e.params;
    const auto mean = ormMean(im[3]);
    const float bright = brightMean(im[4]);
    float c[SurfaceMaterials::ConstantFloats] = {
        p.normalScale, p.ySign, p.roughness, p.metallic,
        p.occlusion, p.specular, has(im[0]), has(im[1]),
        view, has(im[2]), has(im[3]), hemi,
        1.0f / p.detailScale, p.detailStrength, std::max(mean[0], 0.05f), std::max(mean[1], 0.05f),
        has(im[4]), std::max(bright, 0.05f), 0.0f, 0.0f};
    // Layered detail: each mask channel's set in its slots; what the
    // shader needs of each, by channel, after the single detail's constants.
    if (e.layered() && !e.mask.empty() && !p.water) {
      const uint32_t mask = load(e.mask, SurfaceMaterials::Use::Mask);
      float anyNormal = 0.0f, anyOrm = 0.0f, anyColour = 0.0f;
      bool any = false;
      for (uint32_t ch = 0; ch < mat::SplatLayers && mask != SurfaceMaterials::NoImage; ++ch) {
        const mat::ManifestSet* s = findSet(e.sets[ch]);
        uint32_t* slot = &im[ChannelSlot[ch]];
        slot[0] = slot[1] = slot[2] = SurfaceMaterials::NoImage;
        c[20 + ch] = 0.0f;
        if (!s) continue;
        setUsed[size_t(s - sets.data())] = true;
        slot[0] = load(s->normal, SurfaceMaterials::Use::Normal);
        slot[1] = load(s->orm, SurfaceMaterials::Use::Orm);
        slot[2] = load(s->albedo, SurfaceMaterials::Use::Albedo);
        const float maps = has(slot[0]) + 2.0f * has(slot[1]) + 4.0f * has(slot[2]);
        if (maps == 0.0f) continue;
        const auto m = ormMean(slot[1]);
        // The weights view's colour of the set: hues a golden angle apart.
        const float hue = std::fmod(float(s->index) * 0.618034f, 1.0f) * 6.0f;
        const float f = hue - std::floor(hue), sat = 0.8f;
        const float rgb[6][3] = {{1, f, 0}, {1 - f, 1, 0}, {0, 1, f}, {0, 1 - f, 1}, {f, 0, 1}, {1, 0, 1 - f}};
        const float* h = rgb[std::min(5, int(hue))];
        for (uint32_t k = 0; k < 3; ++k) c[40 + 4 * k + ch] = 1.0f - sat + sat * h[k];
        c[20 + ch] = 1.0f / s->scale;
        c[24 + ch] = std::max(m[0], 0.05f);
        c[28 + ch] = std::max(m[1], 0.05f);
        c[32 + ch] = std::max(brightMean(slot[2]), 0.05f);
        c[36 + ch] = maps;
        anyNormal = std::max(anyNormal, has(slot[0]));
        anyOrm = std::max(anyOrm, has(slot[1]));
        anyColour = std::max(anyColour, has(slot[2]));
        any = true;
      }
      if (any) {
        im[MaskSlot] = mask;
        c[9] = anyNormal;
        c[10] = anyOrm;
        c[16] = anyColour;
        d.layered = true;
      } else {
        // No usable mask or set: the material line's single detail.
        for (uint32_t ch = 0; ch < mat::SplatLayers; ++ch) c[20 + ch] = 0.0f;
        im[2] = load(e.detailNormal, SurfaceMaterials::Use::Normal);
        im[3] = load(e.detailOrm, SurfaceMaterials::Use::Orm);
        im[4] = load(e.detailAlbedo, SurfaceMaterials::Use::Albedo);
      }
    }
    std::copy(std::begin(c), std::end(c), d.constants);
    d.water = p.water != 0;
    if (c[6] + c[7] + c[9] + c[10] + c[16] > 0.0f || d.water) batch.materials.push_back(d);
  }
  batch.detailSets = uint32_t(std::count(setUsed.begin(), setUsed.end(), true));
  batch.decodeMs = Ms(begin);
  return batch;
}

Rc<DxvkImageView> Upload(const Rc<DxvkDevice>& device, const Rc<DxvkContext>& ctx,
                         const SurfaceMaterials::Prepared& px) {
  DxvkBufferCreateInfo b;
  b.size = px.data.size();
  b.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  b.stages = VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_HOST_BIT;
  b.access = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_HOST_WRITE_BIT;
  b.debugName = "War3 surface material staging";
  auto staging = device->createBuffer(b, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  std::memcpy(staging->mapPtr(0), px.data.data(), px.data.size());
  DxvkImageCreateInfo i;
  i.type = VK_IMAGE_TYPE_2D;
  i.extent = {px.width, px.height, 1};
  i.format = px.format;
  i.sampleCount = VK_SAMPLE_COUNT_1_BIT;
  i.numLayers = 1;
  i.mipLevels = px.levels;
  i.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  i.stages = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  i.access = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
  i.layout = VK_IMAGE_LAYOUT_GENERAL;
  i.debugName = "War3 surface material";
  auto image = device->createImage(i, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  DxvkImageViewKey k;
  k.format = i.format;
  k.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
  k.mipCount = px.levels;
  k.layerCount = 1;
  k.layout = i.layout;
  k.viewType = VK_IMAGE_VIEW_TYPE_2D;
  k.aspects = VK_IMAGE_ASPECT_COLOR_BIT;
  auto view = image->createView(k);
  ctx->initImage(image, VK_IMAGE_LAYOUT_UNDEFINED);
  for (uint32_t level = 0; level < px.levels; ++level) {
    const VkExtent3D extent = {std::max(1u, px.width >> level), std::max(1u, px.height >> level), 1};
    ctx->copyBufferToImage(image, {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1}, {}, extent,
                           staging, px.offsets[level], 0, 0, px.format);
  }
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

void SurfaceMaterials::beginFrame(const Rc<DxvkDevice>& device, uint64_t completed) {
  if (m_frameBytes) {
    ++m_stats.uploadFrames;
    m_stats.worstFrameUploadMs = std::max(m_stats.worstFrameUploadMs, m_frameUploadMs);
  }
  m_frameBytes = 0;
  m_frameUploadMs = 0;
  // A sampled frame ends at the next frame: its stamps are read once completed.
  m_sampling = false;
  collectTiming(completed);
  m_sampleFrame = !(m_frames++ % 32) && !m_submission;
  if (m_sampleFrame) {
    try {
      if (!m_clockChecked) {
        m_clockChecked = true;
        uint32_t count = 0;
        auto query = device->vki()->vkGetPhysicalDeviceQueueFamilyProperties;
        query(device->adapter()->handle(), &count, nullptr);
        std::vector<VkQueueFamilyProperties> props(count);
        query(device->adapter()->handle(), &count, props.data());
        const auto family = device->queues().graphics.queueFamily;
        const unsigned bits = family < count ? props[family].timestampValidBits : 0;
        if (bits && bits <= 64) m_tickMask = UINT64_MAX >> (64 - bits);
        m_periodUs = device->properties().core.properties.limits.timestampPeriod / 1000.0;
        if (m_tickMask && device->features().vk12.hostQueryReset) m_timestamps = new Timestamps(device);
      }
      m_sampleFrame = m_timestamps != nullptr && m_timestamps->pool;
      if (m_sampleFrame) {
        m_partial = false;
        m_stampCount = 0;
        m_timedLayered.assign(MaxTimedDraws, 0);
        m_timestamps->vk->vkResetQueryPool(device->handle(), m_timestamps->pool, 0, 2 * MaxTimedDraws);
      }
    } catch (...) { m_sampleFrame = false; }
  }
}

SurfaceMaterials::Timestamps::Timestamps(const Rc<DxvkDevice>& device) : vk(device->vkd()) {
  VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
  info.queryType = VK_QUERY_TYPE_TIMESTAMP;
  info.queryCount = 2 * MaxTimedDraws;
  if (vk->vkCreateQueryPool(vk->device(), &info, nullptr, &pool) != VK_SUCCESS) pool = VK_NULL_HANDLE;
}

SurfaceMaterials::Timestamps::~Timestamps() {
  if (pool) vk->vkDestroyQueryPool(vk->device(), pool, nullptr);
}

void SurfaceMaterials::beginTiming(const Rc<DxvkDevice>&, const Rc<DxvkCommandList>& list, uint64_t submission) {
  // A draw that never ended (it threw) leaves its begin stamp written: drop the frame.
  if (m_sampling) { m_partial = true; m_sampleFrame = false; }
  m_sampling = false;
  if (!m_sampleFrame) return;
  try {
    if (m_stampCount == MaxTimedDraws) { m_partial = true; m_sampleFrame = false; return; }
    if (m_submission != submission) list->track(m_timestamps);
    m_submission = submission;
    list->cmdWriteTimestamp(DxvkCmdBuffer::ExecBuffer, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                            m_timestamps->pool, 2 * m_stampCount);
    m_sampling = true;
  } catch (...) { m_partial = true; m_sampleFrame = false; }
}

void SurfaceMaterials::endTiming(const Rc<DxvkCommandList>& list) {
  if (!m_sampling) return;
  m_sampling = false;
  list->cmdWriteTimestamp(DxvkCmdBuffer::ExecBuffer, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                          m_timestamps->pool, 2 * m_stampCount + 1);
  m_timedLayered[m_stampCount] = m_boundLayered ? 1u : 0u;
  ++m_stampCount;
}

void SurfaceMaterials::collectTiming(uint64_t completed) {
  if (!m_submission || completed < m_submission) return;
  if (m_stampCount && !m_partial) {
    std::vector<uint64_t> stamps(2 * m_stampCount);
    const auto result = m_timestamps->vk->vkGetQueryPoolResults(m_timestamps->vk->device(), m_timestamps->pool, 0,
        2 * m_stampCount, stamps.size() * sizeof(uint64_t), stamps.data(), sizeof(uint64_t), VK_QUERY_RESULT_64_BIT);
    if (result == VK_NOT_READY) return;
    if (result == VK_SUCCESS) {
      double us = 0, layeredUs = 0;
      for (uint32_t i = 0; i < m_stampCount; ++i) {
        const double t = double((stamps[2 * i + 1] - stamps[2 * i]) & m_tickMask) * m_periodUs;
        us += t;
        if (m_timedLayered[i]) { layeredUs += t; ++m_stats.gpuLayeredDraws; }
      }
      ++m_stats.gpuSamples;
      m_stats.gpuDraws += m_stampCount;
      m_stats.gpuTotalUs += us;
      m_stats.gpuLayeredUs += layeredUs;
      m_stats.gpuMaxUs = std::max(m_stats.gpuMaxUs, us);
    }
  }
  m_submission = 0;
  m_stampCount = 0;
}

// A generation's materials: constants now, images as draws need them.
void SurfaceMaterials::adopt(const Rc<DxvkDevice>& device, Batch& batch) {
  m_entries.clear();
  m_cpu = std::move(batch.images);
  m_views.assign(m_cpu.size(), nullptr);
  m_stats.materials = m_stats.waterTypes = m_stats.layered = 0;
  m_stats.detailSets = batch.detailSets;
  m_stats.images = uint32_t(m_cpu.size());
  m_stats.compressed = m_stats.luminance = 0;
  for (const auto& image : m_cpu) {
    m_stats.compressed += image.format == VK_FORMAT_BC5_UNORM_BLOCK ? 1u : 0u;
    m_stats.luminance += image.format == VK_FORMAT_BC4_UNORM_BLOCK ? 1u : 0u;
  }
  for (auto& d : batch.materials) {
    if (d.index >= mat::MaxMaterials) continue;
    if (m_entries.size() <= d.index) m_entries.resize(d.index + 1);
    auto& e = m_entries[d.index];
    // A water type is drawn by the water shader: it needs no images or constants.
    if (d.water) { e = {}; e.water = true; ++m_stats.waterTypes; continue; }
    try {
      std::copy(std::begin(d.images), std::end(d.images), e.images);
      e.layered = d.layered;
      DxvkBufferCreateInfo info;
      info.size = sizeof(d.constants);
      info.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
      info.stages = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_HOST_BIT;
      info.access = VK_ACCESS_UNIFORM_READ_BIT | VK_ACCESS_HOST_WRITE_BIT;
      info.debugName = "War3 surface material constants";
      e.constants = device->createBuffer(info, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
      std::memcpy(e.constants->mapPtr(0), d.constants, sizeof(d.constants));
      e.detail = e.layered || d.images[2] != NoImage || d.images[3] != NoImage || d.images[4] != NoImage;
      e.valid = std::any_of(std::begin(e.images), std::end(e.images), [](uint32_t i) { return i != NoImage; });
      m_stats.materials += e.valid ? 1u : 0u;
      m_stats.layered += e.valid && e.layered ? 1u : 0u;
    } catch (const std::exception& error) {
      e = {};
      std::fprintf(stderr, "surface_materials constants failed: material %u: %s\n", d.index, error.what());
    }
  }
  m_stats.decodeMs += batch.decodeMs;
  std::fprintf(stderr, "surface_materials generation=%u materials=%u layered=%u detail_sets=%u water=%u images=%u bc5=%u bc4=%u decode_ms=%.1f%s%s\n",
      m_generation, m_stats.materials, m_stats.layered, m_stats.detailSets, m_stats.waterTypes, m_stats.images,
      m_stats.compressed, m_stats.luminance, batch.decodeMs,
      batch.error.empty() ? "" : " errors=", batch.error.c_str());
}

// The entry's images on the GPU, within this frame's upload budget.
bool SurfaceMaterials::resident(const Rc<DxvkDevice>& device, const Rc<DxvkContext>& ctx, const Entry& e) {
  if (m_flat == nullptr) {
    Prepared flat;
    flat.format = VK_FORMAT_B8G8R8A8_UNORM;
    flat.width = flat.height = flat.levels = 1;
    flat.data = {255, 128, 128, 255}; // a flat normal; never read where a map is missing
    flat.offsets = {0};
    m_flat = Upload(device, ctx, flat);
  }
  for (uint32_t image : e.images) {
    if (image == NoImage || image >= m_views.size() || m_views[image] != nullptr) continue;
    auto& cpu = m_cpu[image];
    if (m_frameBytes && m_frameBytes + cpu.data.size() > UploadBudget) return false;
    const auto begin = Clock::now();
    m_views[image] = Upload(device, ctx, cpu);
    const double ms = Ms(begin);
    m_frameBytes += cpu.data.size();
    m_frameUploadMs += ms;
    m_stats.uploadMs += ms;
    m_stats.gpuBytes += cpu.data.size();
    cpu.data = {};
    cpu.data.shrink_to_fit();
  }
  return true;
}

bool SurfaceMaterials::loaded(const Rc<DxvkDevice>& device, DWORD gamePid, uint32_t generation) {
  if (generation != m_generation) {
    // A new map: its folder replaces the last one's.
    if (m_pending.valid()) m_pending.wait();
    m_generation = generation;
    m_ready = false;
    m_entries.clear();
    m_cpu.clear();
    m_views.clear();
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
    adopt(device, batch);
  }
  return true;
}

bool SurfaceMaterials::water(const Rc<DxvkDevice>& device, DWORD gamePid, uint64_t tag) {
  const uint32_t generation = uint32_t(tag >> 32), index = uint32_t(tag);
  if (!loaded(device, gamePid, generation) || index >= m_entries.size() || !m_entries[index].water) return false;
  ++m_stats.waterDraws;
  return true;
}

bool SurfaceMaterials::bind(const Rc<DxvkDevice>& device, const Rc<DxvkContext>& ctx, DWORD gamePid,
    uint64_t tag, const Rc<DxvkShader>& stockVS, const Rc<DxvkShader>& stockFS) {
  m_boundDetail = false;
  const uint32_t generation = uint32_t(tag >> 32), index = uint32_t(tag);
  if (!loaded(device, gamePid, generation)) return false;
  if (index >= m_entries.size() || !m_entries[index].valid) { ++m_stats.refused; return false; }
  const auto& e = m_entries[index];
  try {
    if (!resident(device, ctx, e)) { ++m_stats.waiting; return false; }
    if (!m_vs) m_vs = createShader(device, stockVS, war3_surface_material_vert, false);
    if (!m_fs) m_fs = createShader(device, stockFS, war3_surface_material, true);
    if (e.layered && !m_fsLayered)
      m_fsLayered = createShader(device, stockFS, war3_surface_material_splat, true, LayeredSlots);
  } catch (const std::exception& error) {
    std::fprintf(stderr, "surface_materials bind failed: material %u: %s\n", index, error.what());
    ++m_stats.refused;
    return false;
  }
  ctx->bindUniformBuffer(VK_SHADER_STAGE_FRAGMENT_BIT, UniformSlot, DxvkBufferSlice(e.constants));
  const uint32_t slots = e.layered ? LayeredSlots : PlainSlots;
  for (uint32_t i = 0; i < slots; ++i) {
    const uint32_t image = e.images[i];
    ctx->bindResourceImageView(VK_SHADER_STAGE_FRAGMENT_BIT, UniformSlot + 1 + i,
        Rc<DxvkImageView>(image != NoImage ? m_views[image] : m_flat));
  }
  ctx->bindShader<VK_SHADER_STAGE_VERTEX_BIT>(Rc<DxvkShader>(m_vs));
  ctx->bindShader<VK_SHADER_STAGE_FRAGMENT_BIT>(Rc<DxvkShader>(e.layered ? m_fsLayered : m_fs));
  m_boundDetail = e.detail;
  m_boundLayered = e.layered;
  m_stats.layeredDraws += e.layered ? 1u : 0u;
  if (!(++m_stats.draws % 20000)) report();
  return true;
}

void SurfaceMaterials::bindSamplers(const Rc<DxvkDevice>& device, const Rc<DxvkContext>& ctx, uint32_t stage7Slot) {
  if (!m_boundDetail) return;
  if (m_detailSampler == nullptr) {
    DxvkSamplerKey key;
    key.setFilter(VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_LINEAR);
    key.setAddressModes(VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_REPEAT);
    key.setAniso(8);
    key.setLodRange(0.0f, 15.0f, 0.0f);
    m_detailSampler = device->createSampler(key);
  }
  ctx->bindResourceSampler(VK_SHADER_STAGE_FRAGMENT_BIT, stage7Slot, Rc<DxvkSampler>(m_detailSampler));
}

void SurfaceMaterials::report() {
  if (m_stats.draws == m_reported && !m_stats.refused && !m_stats.waterDraws && !m_stats.hiddenGround) return;
  m_reported = m_stats.draws;
  std::fprintf(stderr, "surface_materials draws=%llu layered_draws=%llu water_draws=%llu hidden_ground=%llu refused=%llu waiting=%llu loads=%llu failed=%llu "
      "materials=%u layered=%u water=%u images=%u bc5=%u bc4=%u gpu_mib=%.1f upload_frames=%llu upload_ms=%.1f worst_frame_upload_ms=%.1f\n",
      (unsigned long long)m_stats.draws, (unsigned long long)m_stats.layeredDraws,
      (unsigned long long)m_stats.waterDraws, (unsigned long long)m_stats.hiddenGround,
      (unsigned long long)m_stats.refused,
      (unsigned long long)m_stats.waiting, (unsigned long long)m_stats.loads, (unsigned long long)m_stats.failedLoads,
      m_stats.materials, m_stats.layered, m_stats.waterTypes, m_stats.images,
      m_stats.compressed, m_stats.luminance, double(m_stats.gpuBytes) / 1048576.0, (unsigned long long)m_stats.uploadFrames,
      m_stats.uploadMs, m_stats.worstFrameUploadMs);
  if (m_stats.gpuSamples)
    std::fprintf(stderr, "surface_materials gpu_frames=%llu draws_per_frame=%.0f frame_us_avg=%.1f frame_us_max=%.1f "
        "layered_us_avg=%.1f us_per_draw=%.2f us_per_layered_draw=%.2f\n",
        (unsigned long long)m_stats.gpuSamples, double(m_stats.gpuDraws) / double(m_stats.gpuSamples),
        m_stats.gpuTotalUs / double(m_stats.gpuSamples), m_stats.gpuMaxUs,
        m_stats.gpuLayeredUs / double(m_stats.gpuSamples),
        m_stats.gpuDraws ? m_stats.gpuTotalUs / double(m_stats.gpuDraws) : 0.0,
        m_stats.gpuLayeredDraws ? m_stats.gpuLayeredUs / double(m_stats.gpuLayeredDraws) : 0.0);
}

}
