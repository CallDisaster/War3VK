#pragma once
#include "sky_atmosphere_pass.h"
namespace warvk::cinema {
class VolumetricCloudsPass {
public:
  void recordInputs(const fs::path&);
  ~VolumetricCloudsPass();
  void run(CinemaGpu& gpu,Look& look,const SkyAtmospherePass& sky,const Rc<DxvkImageView>& color,bool compositeToScene=true);
  const Rc<DxvkImageView>& probe(CinemaGpu&,const Look&,const SkyAtmospherePass&,Vector4 reference);
  const Image& environment(CinemaGpu&,const Look&,Vector4 reference,const SkyAtmospherePass& primary,rt::FilmTimers* timers=nullptr);
  const Image& importance() const {return directions;}
  const Image& panorama() const {return environmentMap;}
  const Rc<DxvkImageView>& resolvedLight(bool fullRes) const {return fullRes?light.sampled:history[(sequence-1)&1].sampled;}
  void composite(CinemaGpu&,const Rc<DxvkImageView>&,bool fullRes);
  void invalidate(){historyValid=false; sequence=0;}
  void auditImages(std::vector<const Image*>& out,bool fullRes,std::vector<const char*>* names=nullptr) const {
    const auto add=[&](const char* name,const Image& image){
      out.push_back(&image);
      if(names)names->push_back(name);
    };
    if(realSeaFrame){
      add("billows",billows); add("sea_irradiance",seaIrradiance);
    }else{
      add("base_noise",base); add("detail_noise",detail); add("weather",weather);
    }
    add("cloud_light",light); add("distance",distance);
    if(!fullRes && historyValid)add("history",history[(sequence-1)&1]);
  }
private:
  struct DispatchInputs {
    FrameUniform uniform;
    std::array<std::array<uintptr_t,3>,8> images{};
    std::array<std::array<uintptr_t,3>,2> seaImages{};
    uint16_t samplerIndex;
  };
  struct InputTrace { fs::path file; std::vector<DispatchInputs> frames; };
  std::unique_ptr<InputTrace> inputTrace;
  void prepareNoise(CinemaGpu&);
  void prepareFields(CinemaGpu&,const Look&,const SkyAtmospherePass&);
  Image billows,seaIrradiance;
  uint64_t billowVersion=UINT64_MAX;
  Image disc,discDistance,clearDepth,environmentMap,directions;
  SkyAtmospherePass referenceSky;
  Image base,detail,weather,light,distance,history[2];
  uint32_t sequence=0;
  bool historyValid=false,realSeaFrame=false;
  Matrix4 previous;
  uint64_t version=UINT64_MAX;
};
}
