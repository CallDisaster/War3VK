// war3_proxy_materials.h - the map's surface materials, tagged on the game's draws
//
// A map may carry WarVK\materials.ini (effects/war3_surface_materials.h): per
// object type a normal map and an occlusion/roughness/metalness map. At the
// first world draw of a map this side reads the table, copies the images out
// of the map into <evidence folder>\Materials\<pid>_<generation> with a
// manifest for the x64 host, and from then on tags each world draw of a listed
// type. A map without the table costs one file lookup. WARVK_MATERIALS=0 turns
// the tags off (for comparisons).
//
// Everything here runs on the game's D3D thread.
#pragma once

#include "../../d3d9_include.h"
#include "../core/war3_d3d9_observer.h"

#include <cstdint>

namespace dxvk::war3::proxy {

// A world draw, before it is sent. S_OK: tagged. S_FALSE: not a listed type.
// A failure is the front end's refusal of the tag.
HRESULT MaterialsDraw(IDirect3DDevice9* device, const WarVKD3D9DrawFacts& facts);

struct MaterialsStatus {
  uint32_t generation = 0, materials = 0, images = 0;
  uint64_t tagged = 0;
};
const MaterialsStatus& MaterialsCurrentStatus();

} // namespace dxvk::war3::proxy
