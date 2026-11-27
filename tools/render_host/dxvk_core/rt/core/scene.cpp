#include "scene.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace warvk::rt::core {
void validateScene(const Scene& scene, const std::vector<Ray>& rays) {
  if (scene.vertices.empty() || scene.vertices.size()%3 || scene.vertices.size()>196605 ||
      scene.instances.empty() || scene.instances.size()>4096 || rays.empty() || rays.size()>16384)
    throw std::invalid_argument("query scene outside triangle/instance/ray bounds");
  const auto finite = [](float f){return std::isfinite(f);};
  for (const auto& v : scene.vertices)
    if (!(finite(v.x) && finite(v.y) && finite(v.z) && finite(v.u) && finite(v.v)))
      throw std::invalid_argument("nonfinite query vertex");
  for (const auto& i : scene.instances) {
    const auto& m = i.objectToWorld;
    const double determinant = double(m[0])*(double(m[5])*m[10]-double(m[6])*m[9])
                             - double(m[1])*(double(m[4])*m[10]-double(m[6])*m[8])
                             + double(m[2])*(double(m[4])*m[9]-double(m[5])*m[8]);
    if (!std::all_of(m.begin(),m.end(),finite) || determinant==0)
      throw std::invalid_argument("invalid affine query instance");
    if (i.material.masked>1 || !finite(i.material.cutoff) || i.material.cutoff<0 || i.material.cutoff>1)
      throw std::invalid_argument("invalid query alpha material");
  }
  for (const auto& r : rays) {
    auto& d = r.directionMax;
    if (!std::all_of(r.originMin.begin(),r.originMin.end(),finite) || !std::all_of(d.begin(),d.end(),finite) ||
        r.originMin[3]<0 || r.originMin[3]>d[3] || (d[0]==0 && d[1]==0 && d[2]==0))
      throw std::invalid_argument("invalid query ray or interval");
  }
}
}
