#pragma once
#include "scene_experiment.h"
namespace warvk::cinema {
void writeSceneReference(std::ostream&,const rt::core::IndexedSet&,const std::vector<rt::core::PosedMesh>&,
                         const Look&,uint32_t,uint32_t,const float*,const rt::core::SunResults&);
}
