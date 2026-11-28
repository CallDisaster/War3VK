// The map's surface-material table, its draw tag and the manifest the host
// reads (src/d3d9/war3/effects/war3_surface_materials.h).
#include "../src/d3d9/war3/effects/war3_surface_materials.h"
#include <cstdio>
#include <cstdlib>

namespace mat = dxvk::war3::materials;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

int main() {
  // Rawcodes as the game stores them.
  CHECK(mat::Rawcode("L053") == 0x4C303533u);
  CHECK(mat::Rawcode("hfoo") == 0x68666F6Fu);
  CHECK(mat::Rawcode("L05") == 0u && mat::Rawcode("L0 3") == 0u && mat::Rawcode("L0533") == 0u);

  std::vector<std::string> errors;
  const auto list = mat::ParseTable(
      "\xef\xbb\xbf; header\r\n"
      "[L053]\r\n normal = Sonne\\a_nor.jpg ; comment\r\n orm=Sonne\\a_arm.jpg\r\n normalY = gl\r\n roughness = 0.5\r\n"
      "[L054]\nnormal = b.tga\nnormalY = dx\nnormalScale = 2\nmetallic = 3\n"   // metallic out of range
      "[L055]\nroughness = 0.2\n"                                                // no image: dropped
      "[bad]\nnormal = c.png\n"                                                  // not a type
      "speculr = 1\n"                                                            // outside a section
      "[L053]\nspecular = 2\n",                                                  // same type again: merged
      &errors);
  CHECK(list.size() == 2);
  if (list.size() == 2) {
    CHECK(list[0].rawcode == 0x4C303533u && list[0].normal == "Sonne\\a_nor.jpg" && list[0].orm == "Sonne\\a_arm.jpg");
    CHECK(list[0].params.ySign == -1.0f && list[0].params.roughness == 0.5f && list[0].params.specular == 2.0f);
    CHECK(list[1].normal == "b.tga" && list[1].orm.empty() && list[1].params.ySign == 1.0f);
    CHECK(list[1].params.normalScale == 2.0f && list[1].params.metallic == 1.0f);
  }
  // A bad metallic, a bad section, a key under it, a key outside, a type without images.
  CHECK(errors.size() == 5);

  // Tag round trip; another kind or a zero generation is not a material.
  const auto tag = mat::Tag(7, 3);
  uint32_t generation = 0, index = 0;
  CHECK(mat::Matches(1, reinterpret_cast<const uint8_t*>(tag.data()), 16, generation, index) && generation == 7 && index == 3);
  auto other = tag; other[2] = 0x534b5930;
  CHECK(!mat::Matches(1, reinterpret_cast<const uint8_t*>(other.data()), 16, generation, index));
  auto none = mat::Tag(0, 3);
  CHECK(!mat::Matches(1, reinterpret_cast<const uint8_t*>(none.data()), 16, generation, index));
  CHECK(!mat::Matches(2, reinterpret_cast<const uint8_t*>(tag.data()), 16, generation, index));
  auto far = mat::Tag(7, mat::MaxMaterials);
  CHECK(!mat::Matches(1, reinterpret_cast<const uint8_t*>(far.data()), 16, generation, index));

  // Manifest round trip; foreign file names are refused.
  mat::Params p;
  p.normalScale = 1.5f; p.ySign = 1.0f; p.roughness = 0.25f; p.metallic = 0.5f; p.occlusion = 0.75f; p.specular = 2.0f;
  const std::string manifest = mat::ManifestLine(0, "t0.jpg", "t1.tga", "", "", "", p) +
      mat::ManifestLine(1, "", "t2.png", "", "", "", mat::Params{}) +
      "material 2 ..\\evil.jpg - 1 -1 1 1 1 1\n" + "material 3 C:x.jpg - 1 -1 1 1 1 1\n" + "material 4 - - 1 -1 1 1 1 1\n";
  const auto entries = mat::ParseManifest(manifest);
  CHECK(entries.size() == 2);
  if (entries.size() == 2) {
    CHECK(entries[0].index == 0 && entries[0].normal == "t0.jpg" && entries[0].orm == "t1.tga");
    CHECK(entries[0].params.normalScale == 1.5f && entries[0].params.ySign == 1.0f && entries[0].params.roughness == 0.25f);
    CHECK(entries[0].params.metallic == 0.5f && entries[0].params.occlusion == 0.75f && entries[0].params.specular == 2.0f);
    CHECK(entries[1].index == 1 && entries[1].normal.empty() && entries[1].orm == "t2.png" && entries[1].params.ySign == -1.0f);
  }
  // Layered detail: sets in their own sections, named by the types in mask channel order.
  {
    std::vector<std::string> layerErrors;
    std::vector<mat::DetailSet> sets;
    const auto layered = mat::ParseTable(
        "[detail:slab]\nnormal = d\\slab_n.png\norm = d\\slab_orm.png\nalbedo = d\\slab_a.png\nscale = 80\n"
        "[detail:talus]\nnormal = d\\talus_n.png\nscale = 4\n"              // scale out of range: stays 256
        "[detail:unused]\nnormal = d\\u.png\n"                               // named by no type: dropped
        "[detail:empty]\nscale = 64\n"                                       // no images
        "[detail:bad name]\n"                                                // not a set name
        "[detail:slab]\nfoo = 1\n"                                           // unknown key
        "[B000]\nnormal = b.png\nmask = b_mask.png\ndetailSets = talus, -, slab\ndetailStrength = 0.5\n"
        "[B001]\ndetailSets = slab\n"                                        // one set, no mask: fine
        "[B002]\ndetailSets = slab, talus\n"                                 // two sets need a mask
        "[B003]\nmask = m.png\ndetailSets = slab, nope, empty\n"            // unknown and empty sets
        "[B004]\nmask = m4.png\n"                                            // a mask without sets
        "[B005]\ndetailSets = a, b, c, d, e\n",                              // five sets
        &layerErrors, &sets);
    CHECK(sets.size() == 2);
    if (sets.size() == 2) {
      CHECK(sets[0].name == "talus" && sets[0].normal == "d\\talus_n.png" && sets[0].scale == 256.0f);
      CHECK(sets[1].name == "slab" && sets[1].orm == "d\\slab_orm.png" && sets[1].albedo == "d\\slab_a.png" &&
            sets[1].scale == 80.0f);
    }
    CHECK(layered.size() == 4); // B004 and B005 have no images
    if (layered.size() == 4) {
      CHECK(layered[0].mask == "b_mask.png" && layered[0].sets == (mat::SplatSets{0, -1, 1, -1}) &&
            layered[0].params.detailStrength == 0.5f);
      CHECK(layered[1].mask.empty() && layered[1].sets == (mat::SplatSets{1, -1, -1, -1}));
      CHECK(layered[2].sets == (mat::SplatSets{1, -1, -1, -1}));
      CHECK(layered[3].mask == "m.png" && layered[3].sets == (mat::SplatSets{1, -1, -1, -1}));
    }
    // scale, bad name, unknown key, two sets without a mask, unknown set, empty set,
    // the mask without sets, five sets, two types without images.
    CHECK(layerErrors.size() == 10);

    // Manifest: the material line carries the first set; the detail set and splat lines follow.
    mat::Params q;
    q.detailScale = 80.0f;
    q.detailStrength = 0.5f;
    const std::string text = mat::ManifestLine(0, "t0.png", "", "t1.png", "t2.png", "t3.png", q) +
        mat::ManifestLine(1, "", "", "", "", "", mat::Params{}) +   // nothing: skipped
        mat::DetailSetLine(0, "t1.png", "t2.png", "t3.png", 80.0f) + mat::DetailSetLine(1, "t4.png", "", "", 256.0f) +
        "detailset 2 ..\\x.png - - 64\n" +                            // foreign file: skipped
        mat::SplatLine(0, "t5.png", {1, -1, 0, -1}) + "splat 0 t6.png 0 0 0 99\n";   // set out of range: skipped
    const auto parsed = mat::ParseManifest(text);
    const auto parsedSets = mat::ParseManifestSets(text);
    CHECK(parsed.size() == 1 && parsedSets.size() == 2);
    if (parsed.size() == 1) {
      CHECK(parsed[0].detailNormal == "t1.png" && parsed[0].params.detailScale == 80.0f);
      CHECK(parsed[0].mask == "t5.png" && parsed[0].sets == (mat::SplatSets{1, -1, 0, -1}) && parsed[0].layered());
    }
    if (parsedSets.size() == 2) {
      CHECK(parsedSets[0].index == 0 && parsedSets[0].normal == "t1.png" && parsedSets[0].albedo == "t3.png" &&
            parsedSets[0].scale == 80.0f);
      CHECK(parsedSets[1].index == 1 && parsedSets[1].normal == "t4.png" && parsedSets[1].orm.empty());
    }
  }
  // A mask without alpha weighs nothing in A; one with any alpha below 255 keeps it.
  {
    uint8_t rgb[8] = {10, 20, 30, 255, 40, 50, 60, 255};
    CHECK(mat::ClearOpaqueMaskAlpha(rgb, 2) && rgb[3] == 0 && rgb[7] == 0 && rgb[0] == 10);
    uint8_t rgba[8] = {10, 20, 30, 255, 40, 50, 60, 254};
    CHECK(!mat::ClearOpaqueMaskAlpha(rgba, 2) && rgba[3] == 255 && rgba[7] == 254);
  }
  // war3map.doo (version 8): a listed rock, an unlisted tree with a dropped-item set, a second rock.
  {
    std::string doo("W3do", 4);
    const auto put = [&](const void* p, size_t n) { doo.append(static_cast<const char*>(p), n); };
    const auto u32 = [&](uint32_t v) { put(&v, 4); };
    const auto f32 = [&](float v) { put(&v, 4); };
    u32(8); u32(11); u32(3);
    const auto doodad = [&](const char* code, float x, float y, float z, uint32_t itemSets) {
      put(code, 4); u32(0); f32(x); f32(y); f32(z); f32(0.5f); f32(1); f32(1); f32(1);
      doo.push_back(char(2)); doo.push_back(char(100));
      u32(itemSets ? 0u : 0xFFFFFFFFu); u32(itemSets);
      for (uint32_t s = 0; s < itemSets; ++s) { u32(1); put("ratf", 4); u32(100); }
      u32(7);
    };
    doodad("L053", -5210.0f, 3100.0f, 2352.25f, 0);
    doodad("LTlt", 10.0f, 20.0f, 0.0f, 1);
    doodad("L053", -4690.0f, 3060.0f, 2592.0f, 0);
    std::vector<mat::Placement> placed;
    CHECK(mat::ParsePlacements(doo, {mat::Rawcode("L053")}, placed));
    CHECK(placed.size() == 2);
    if (placed.size() == 2)
      CHECK(placed[0].rawcode == 0x4C303533u && placed[0].x == -5210.0f && placed[1].z == 2592.0f);
    std::vector<mat::Placement> cut;
    CHECK(!mat::ParsePlacements(std::string_view(doo).substr(0, doo.size() - 3), {mat::Rawcode("L053")}, cut));
    CHECK(!mat::ParsePlacements("W3dx", {mat::Rawcode("L053")}, cut));
  }
  std::printf("%s (%d failures)\n", failures ? "FAILED" : "passed", failures);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
