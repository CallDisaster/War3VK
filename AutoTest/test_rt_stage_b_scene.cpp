#include "../tools/render_host/dxvk_core/rt/core/scene.h"

#include <iostream>
#include <limits>
#include <stdexcept>

using namespace warvk::rt::core;

int main() {
  Scene scene;
  scene.vertices = {{0,0,0,0,0,0,{}},{1,0,0,0,1,0,{}},{0,1,0,0,0,1,{}}};
  Instance instance{};
  instance.objectToWorld = {-1,0,0,3, 0,2,0,0, 0,0,1,1};
  instance.material = {0xff00ffff,0.5f,1};
  scene.instances.push_back(instance);
  std::vector<Ray> rays = {{{0,0,2,0},{0,0,-1,5}}};
  validateScene(scene,rays);
  auto reject = [&](auto mutate) {
    auto s=scene; auto r=rays;
    mutate(s,r);
    try { validateScene(s,r); } catch (const std::invalid_argument&) { return 1; }
    return 0;
  };
  int rejected=0;
  rejected+=reject([](auto& s,auto&){s.vertices.pop_back();});
  rejected+=reject([](auto& s,auto&){s.instances.clear();});
  rejected+=reject([](auto& s,auto&){s.vertices[0].u=std::numeric_limits<float>::quiet_NaN();});
  rejected+=reject([](auto& s,auto&){s.instances[0].objectToWorld[5]=0;});
  rejected+=reject([](auto& s,auto&){s.instances[0].material.masked=2;});
  rejected+=reject([](auto& s,auto&){s.instances[0].material.cutoff=1.2f;});
  rejected+=reject([](auto&,auto& r){r[0].directionMax={0,0,0,1};});
  rejected+=reject([](auto&,auto& r){r[0].originMin[3]=6;});
  validateScene(scene,rays);
  std::cout << rejected << "/8 invalid inputs rejected, mirrored input accepted before and after\n";
  return rejected!=8;
}
