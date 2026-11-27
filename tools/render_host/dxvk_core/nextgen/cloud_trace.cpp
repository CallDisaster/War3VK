#include "cloud_trace.h"
#include "wic_image_io.h"
#include <warvk_rt_trace_depth.h>
#include <cmath>
#include "../../../../src/util/sha1/sha1_util.h"
#include <iomanip>
#include <windows.h>
#include <bcrypt.h>
namespace warvk::cinema {
namespace {
std::string hashPixels(const void* data,size_t bytes) {
  // The OS provider selects the CPU's accelerated SHA implementation.
  Sha1Digest digest;
  if(BCryptHash(BCRYPT_SHA1_ALG_HANDLE,nullptr,0,
                static_cast<PUCHAR>(const_cast<void*>(data)),ULONG(bytes),digest.data(),ULONG(digest.size()))<0)
    throw std::runtime_error("cloud trace digest failed");
  return Sha1Hash(digest).toString();
}
}
CloudTrace::CloudTrace(const fs::path& directory,bool lighting,bool termsOnly,const char* logName):output(directory),exportDisc(_wgetenv(L"WARVK_CLOUD_DISC_CHECK")!=nullptr),exportLighting(lighting),log(directory/(logName?logName:termsOnly?"lighting_terms.jsonl":lighting?"radiance.jsonl":"intermediates.jsonl")) {
  log.exceptions(std::ios::badbit|std::ios::failbit);
}
void CloudTrace::image(CinemaGpu& gpu,const char* label,const Rc<DxvkImage>& image) {
  const auto& i=image->info();
  const auto aspect=image->formatInfo()->aspectMask;
  const auto bytes=VkDeviceSize(i.extent.width)*i.extent.height*i.extent.depth*image->formatInfo()->elementSize;
  auto& dst=copies[label];
  if(!dst || dst->info().size!=bytes){
    DxvkBufferCreateInfo b;b.size=bytes;b.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    b.stages=VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_HOST_BIT;b.access=VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_HOST_READ_BIT;
    dst=gpu.device->createBuffer(b,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT|VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
  }
  gpu.ctx->copyImageToBuffer(dst,0,0,0,i.format,image,{aspect,0,0,1},{},i.extent);
}
void CloudTrace::sampledDepth(CinemaGpu& gpu) {
  const auto extent=gpu.sceneDepth.image->info().extent;
  if(!decodedDepth.image || decodedDepth.image->info().extent.width!=extent.width ||
     decodedDepth.image->info().extent.height!=extent.height)
    decodedDepth=gpu.image(extent,VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT);
  // The sampled D32 snapshot has no transfer-source usage. Read the very view
  // consumed by the march without renaming or changing its original allocation.
  gpu.sample(2,gpu.sceneDepth.sampled);
  gpu.store(8,decodedDepth);
  gpu.dispatch(gpu.shaders.get("warvk_rt_trace_depth.comp",warvk_rt_trace_depth,std::size(warvk_rt_trace_depth)),
               {(extent.width+7)/8,(extent.height+7)/8,1});
  image(gpu,"cloud_depth",decodedDepth.image);
}
void CloudTrace::frameUniform(const FrameUniform& frame){uniform=frame;constants=Sha1Hash::compute(frame).toString();}
void CloudTrace::finishTerm(const char* label,VkExtent3D size,double time,bool panorama){
  auto src=static_cast<const uint16_t*>(copies.at("term")->mapPtr(0));
  auto owner=panorama?nullptr:static_cast<const float*>(copies.at("owner")->mapPtr(0));
  std::vector<uint8_t> bgra(size_t(size.width)*size.height*4,0);
  // Precompute the display transfer for the finite unsigned half domain.
  static const auto display=[]{
    std::array<uint8_t,32768> table{};
    for(unsigned i=0;i<table.size();++i){
      unsigned e=i>>10,m=i&1023;float x=std::ldexp(float(e?1024+m:m),e?int(e)-25:-24);
      float s=x<=.0031308f?12.92f*x:1.055f*std::pow(x,1.f/2.4f)-.055f;
      table[i]=uint8_t(std::clamp(std::lround(255*s),0l,255l));
    }return table;
  }();
  for(uint32_t y=0;y<size.height;++y){
    auto row=panorama?std::clamp(int((1+std::cos((y+.5)*3.14159265359/size.height))*.5*size.height),0,int(size.height)-1):int(y);
    for(uint32_t x=0;x<size.width;++x){
      size_t i=4*(size_t(y)*size.width+x),s=4*(size_t(row)*size.width+x);
      if(owner && owner[s+3]<=0)continue;
      for(size_t k=0;k<3;++k){auto bits=src[s+2-k];bgra[i+k]=(bits&0x8000)?0:display[bits];}
      bgra[i+3]=255;
    }
  }
  std::string name=std::string(label)+"-"+std::to_string(std::llround(time*1000000))+".png";
  writePng(output/name,size.width,size.height,bgra.data());
  log<<"{\"t\":"<<std::setprecision(15)<<time<<",\"term\":\""<<label<<"\",\"image\":\""<<name<<'\"';
  if(panorama)
    log<<",\"linear_fp16_sha1\":\""<<hashPixels(src,size_t(size.width)*size.height*8)<<'\"';
  log<<"}\n"<<std::flush;
}
void CloudTrace::terms(const void* data,size_t bytes){
  if(!data)return;
  std::ofstream raw(output/("terms-"+std::to_string(exportFrame+1)+".bin"),std::ios::binary);
  raw.exceptions(std::ios::badbit|std::ios::failbit);raw.write(static_cast<const char*>(data),bytes);
}
void CloudTrace::finishSpectral(double time,const Look& look,unsigned mistCascades,float mistAgreement){
  const auto dome=static_cast<const float*>(copies.at("xyz")->mapPtr(0));
  constexpr unsigned w=256,h=160;
  constexpr double pi=3.14159265358979323846;
  double skyLux=0,zen[3]{};
  for(unsigned y=h/2;y<h;y++){
    double el=pi*((y+.5)/h-.5);
    double weight=std::cos(el)*std::sin(el)*2*pi*pi/(w*h);
    for(unsigned x=0;x<w;x++){
      const auto p=dome+4*(y*w+x);skyLux+=p[1]*weight;
      if(y==h-1)for(int k=0;k<3;k++)zen[k]+=p[k]/w;
    }
  }
  const auto& image=copies.at("colour");
  if(look.catalog && _wgetenv(L"WARVK_CATALOG_PHOTOMETRY") && !fs::exists(output/"catalog-scene.rgba32f")){
    for(const auto* label:{"beam","colour"}){
      auto& b=copies.at(label);
      std::ofstream raw(output/(std::string(label)=="beam"?"catalog-beam.rgba16f":"catalog-scene.rgba32f"),std::ios::binary);
      raw.exceptions(std::ios::failbit|std::ios::badbit);
      raw.write(static_cast<const char*>(b->mapPtr(0)),b->info().size);
    }
  }
  const auto pixels=static_cast<const uint16_t*>(image->mapPtr(0));
  const bool fp32=bool(look.catalog);
  const size_t count=image->info().size/(fp32?16:8);
  size_t black=0,clipped=0,nonfinite=0,aboveOne=0;
  double logSum=0,peak=0;
  static const auto radiance=[]{
    std::array<double,32768> table{};
    for(unsigned bits=0;bits<31744;bits++){
      const unsigned exponent=bits>>10,mantissa=bits&1023;
      table[bits]=32768.*std::ldexp(double(exponent?1024+mantissa:mantissa),exponent?int(exponent)-25:-24);
    }
    return table;
  }();
  for(size_t i=0;i<count;i++){
    if(fp32){
      auto p=static_cast<const float*>(image->mapPtr(0))+4*i;
      double y=32768.*(.2126*p[0]+.7152*p[1]+.0722*p[2]);
      nonfinite+=!std::isfinite(y);clipped+=std::max({p[0],p[1],p[2]})>=65504.f;
      peak=std::max(peak,y);aboveOne+=y>1228.8;black+=y==0;
      logSum+=std::log(std::max(.0001,y));continue;
    }
    const auto p=pixels+4*i;
    const auto high=std::max({p[0],p[1],p[2]});
    nonfinite+=high>=0x7c00;clipped+=high>=0x7bff;
    const double y=.2126*radiance[p[0]&32767]+.7152*radiance[p[1]&32767]+.0722*radiance[p[2]&32767];
    peak=std::max(peak,y);aboveOne+=y>1228.8;black+=y==0;
    logSum+=std::log(std::max(.0001,y));
  }
  const auto hemi=static_cast<const uint16_t*>(copies.at("ambient")->mapPtr(0));
  const auto hemiY=[&](unsigned k){
    if(fp32){
      auto p=static_cast<const float*>(copies.at("ambient")->mapPtr(0))+k;
      return 1228.8*(.2126*p[0]+.7152*p[1]+.0722*p[2]);
    }
    return (.2126*radiance[hemi[k]&32767]+.7152*radiance[hemi[k+1]&32767]+.0722*radiance[hemi[k+2]&32767])*(1228.8/32768.);
  };
  const auto exposure=static_cast<const float*>(copies.at("exposure")->mapPtr(0));
  double total=std::max(1e-15,zen[0]+zen[1]+zen[2]);
  log<<std::setprecision(12)<<"{\"time\":"<<time<<",\"sun_deg\":"<<look.sunElevation
     <<",\"observer_km\":"<<look.u.altitude.x+(look.u.eyeTime.z-look.u.altitude.y)*look.u.altitude.z
     <<",\"diffuse_lux\":"<<skyLux<<",\"direct_horizontal_lux\":"<<dome[3]
     <<",\"mist_cascades\":"<<mistCascades<<",\"mist_sun_dot\":"<<mistAgreement
     <<",\"sky_mean_cd_m2\":"<<hemiY(0)+hemiY(4)<<",\"upper_half_contribution_cd_m2\":"<<hemiY(0)
     <<",\"ev100\":"<<exposure[2]<<",\"meter_lux\":"<<exposure[1]<<",\"log_mean_exposed\":"<<std::exp(logSum/count)*exposure[0]/32768.
     <<",\"horizontal_lux\":"<<skyLux+dome[3]<<",\"zenith_xy\":["<<zen[0]/total<<','<<zen[1]/total
     <<"],\"zenith_cd_m2\":"<<zen[1]<<",\"frame_log_mean_cd_m2\":"<<std::exp(logSum/count)<<",\"pregrade_log_mean_cd_m2\":"<<std::exp(logSum/count)
     <<",\"pregrade_peak_cd_m2\":"<<peak<<",\"nonfinite_pixels\":"<<nonfinite<<",\"pixels_above_authored_white\":"<<aboveOne<<",\"pregrade_black_fraction\":"<<double(black)/count<<",\"pregrade_clipped_fraction\":"<<double(clipped)/count<<"}\n"<<std::flush;
  if(_wgetenv(L"WARVK_SPECTRAL_EXPORT_XYZ")){
    std::ofstream file(output/("dome-"+std::to_string(++exportFrame)+".rgba32f"),std::ios::binary);
    file.exceptions(std::ios::badbit|std::ios::failbit);file.write(reinterpret_cast<const char*>(dome),w*h*16);
  }
}
void CloudTrace::finish(double time){
  if(exportLighting){
    ++exportFrame;
    log << std::setprecision(15) << "{\"frame\":" << exportFrame << ",\"time\":" << time << ",\"images\":{";
    bool comma=false;
    for(const auto& [name,b]:copies){
      const auto file=name+"-"+std::to_string(exportFrame)+(name=="position"?".rgba32f":".rgba16f");
      std::ofstream raw(output/file,std::ios::binary);raw.exceptions(std::ios::badbit|std::ios::failbit);
      raw.write(static_cast<const char*>(b->mapPtr(0)),b->info().size);
      if(comma)log << ',';
      log << '"' << name << "\":\"" << file << '"';comma=true;
    }
    log << "}}\n" << std::flush;return;
  }
  std::ofstream uniforms(output/"frame_uniforms.bin",std::ios::binary|std::ios::app);
  uniforms.exceptions(std::ios::badbit|std::ios::failbit);
  uniforms.write(reinterpret_cast<const char*>(&uniform),sizeof(uniform));
  log << std::setprecision(15) << "{\"t\":" << time << ",\"uniform\":\"" << constants << '"';
  for(auto& [name,b]:copies)log << ",\"" << name << "\":\"" << hashPixels(b->mapPtr(0),b->info().size) << '"';
  log << "}\n" << std::flush;
  // Fixture-only depth and transmittance witness. The late trace stages these
  // images after the final colour copy, and finish runs after its fence.
  if(_wgetenv(L"WARVK_CLOUD_SEA_CHECK")){
    for(const auto& [label,filename]:{std::pair{"billows","billows.rgba16f"},std::pair{"cloud_depth","raster-depth.r32"},
        std::pair{"distance","cloud-distance.r32"},std::pair{"cloud_light","cloud-light.rgba16f"}}){
      auto it=copies.find(label);
      if(it==copies.end())continue;
      const auto& b=it->second;
      std::ofstream file(output/filename,std::ios::binary);
      file.exceptions(std::ios::badbit|std::ios::failbit);
      file.write(static_cast<const char*>(b->mapPtr(0)),b->info().size);
    }
  }
  if(exportDisc) {
    for(auto name:{"cloud_light","transmittance","disc"}) {
      auto it=copies.find(name);
      if(it==copies.end())continue;
      auto& b=it->second;
      std::ofstream file(output/(std::string(name)+".rgba16f"),std::ios::binary);
      file.exceptions(std::ios::badbit|std::ios::failbit);
      file.write(static_cast<const char*>(b->mapPtr(0)),b->info().size);
    }
    std::ofstream frame(output/"cloud_frame.bin",std::ios::binary);
    frame.exceptions(std::ios::badbit|std::ios::failbit);
    frame.write(reinterpret_cast<const char*>(&uniform),sizeof(uniform));
  }
}
}
