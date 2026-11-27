#pragma once
#include "cinema_gpu.h"
#include <fstream>
namespace warvk::cinema {
// Optional fixture diagnostic. All maps are read after the existing PNG fence.
class CloudTrace {
public:
  explicit CloudTrace(const fs::path& directory,bool lighting=false,bool termsOnly=false,const char* logName=nullptr);
  void image(CinemaGpu&,const char* label,const Rc<DxvkImage>&);
  void sampledDepth(CinemaGpu&);
  void frameUniform(const FrameUniform&);
  void finishTerm(const char* label,VkExtent3D size,double time,bool panorama);
  void terms(const void* data,size_t bytes);
  void finish(double time);
  void finishSpectral(double time,const Look& look,unsigned mistCascades,float mistAgreement);
private:
  Image decodedDepth;
  fs::path output;
  bool exportDisc=false,exportLighting=false;
  unsigned exportFrame=0;
  FrameUniform uniform;
  std::ofstream log;
  std::map<std::string,Rc<DxvkBuffer>> copies;
  std::string constants;
};
}
