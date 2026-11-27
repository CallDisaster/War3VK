#include "scene_experiment.h"
#include "../rt/ray_dxvk.h"
#include "scene_reference.h"
#include "depth_camera.h"
#include <algorithm>
#include <cmath>
#include <iomanip>

namespace warvk::cinema {
DrawBounds DrawBounds::from(const Primitive& prim) {
  DrawBounds b; b.lo={INFINITY,INFINITY,INFINITY,1};b.hi={-INFINITY,-INFINITY,-INFINITY,1};
  for(auto& v:prim.vertices) for(size_t k=0;k<3;++k) {
    b.lo[k]=std::min(b.lo[k],v.position[k]);b.hi[k]=std::max(b.hi[k],v.position[k]);
  }
  return b;
}
bool DrawBounds::visible(const Matrix4& clip) const {
  unsigned outside=63;
  for(unsigned i=0;i<8 && outside;++i) {
    auto p=clip*Vector4{i&1?hi.x:lo.x,i&2?hi.y:lo.y,i&4?hi.z:lo.z,1};
    float e=0.001f+1e-5f*std::max({std::abs(p.x),std::abs(p.y),std::abs(p.z),std::abs(p.w)});
    unsigned mask=(p.x < -p.w-e)|((p.x>p.w+e)<<1)|((p.y < -p.w-e)<<2)|((p.y>p.w+e)<<3)|
                  ((p.z < -e)<<4)|((p.z>p.w+e)<<5);
    outside &= mask;
  }
  return !outside;
}
SceneExperiment::SceneExperiment(fs::path dir,const rt::core::RayDevice* device):FilmGeometry(true),ray(device),output(std::move(dir)) {}
void SceneExperiment::reset() { query=nullptr;previous.clear();resetGeometry(); }
void FilmGeometry::resetGeometry(){source={};views.clear();poses.clear();canReject.clear();}
uint32_t FilmGeometry::primitive(const Primitive& p,const Pixels* image,const Rc<DxvkImageView>& texture) {
  if(p.material.alpha==Material::Blend) throw std::invalid_argument("BLEND needs a ray material policy");
  rt::core::IndexedMesh m;
  m.masked=p.material.alpha==Material::Mask;m.doubleSided=p.material.doubleSided;
  m.cutoff=p.material.cutoff;m.baseAlpha=p.material.base.w;m.indices=p.indices;m.vertices.reserve(p.vertices.size());
  for(const auto& v:p.vertices) m.vertices.push_back({v.position[0],v.position[1],v.position[2],v.color[3],v.uv[0],v.uv[1]});
  // Fill the fixed-size descriptor array even for an all-opaque scene.
  if(!keepReference || m.masked || views.empty()){
    auto it=std::find(views.begin(),views.end(),texture);
    m.texture=uint32_t(it-views.begin());
    if(it==views.end()){
      rt::core::AlphaView alpha{texture->handle(),image?image->width:1u,image?image->height:1u,{}};
      if(keepReference && m.masked && image){ alpha.texels.reserve(size_t(image->width)*image->height);
        for(size_t i=3;i<image->bgra.size();i+=4) alpha.texels.push_back(image->bgra[i]);
      } else alpha.texels={255};
      source.textures.push_back(std::move(alpha));views.push_back(texture);
    }
  }
  if(!keepReference){
    m.baseMetal={p.material.base.x,p.material.base.y,p.material.base.z,p.material.metallic};
    m.hitAttributes.reserve(p.vertices.size());
    for(const auto& v:p.vertices){
      const float l=std::abs(v.normal[0])+std::abs(v.normal[1])+std::abs(v.normal[2]);
      float x=l?v.normal[0]/l:0,y=l?v.normal[1]/l:0;
      if(v.normal[2]<0){
        float oldX=x;
        x=std::copysign(1-std::abs(y),oldX); y=std::copysign(1-std::abs(oldX),y);
      }
      uint32_t normal=uint16_t(std::lround(x*32767))|(uint32_t(uint16_t(std::lround(y*32767)))<<16);
      uint32_t color=0;
      for(uint32_t k=0;k<4;++k)color|=uint32_t(std::lround(std::clamp(v.color[k],0.f,1.f)*255))<<(8*k);
      m.hitAttributes.push_back({normal,color});
    }
  }
  bool potential=false;
  if(keepReference && m.masked){
    const auto& tex=source.textures.at(m.texture).texels;
    float texMin=*std::min_element(tex.begin(),tex.end())/255.f;
    float vertexMin=std::min_element(m.vertices.begin(),m.vertices.end(),[](const auto& a,const auto& b){return a.alpha<b.alpha;})->alpha;
    potential=texMin*vertexMin*m.baseAlpha<m.cutoff;
  }
  canReject.push_back(potential);
  source.meshes.push_back(std::move(m)); return uint32_t(source.meshes.size()-1);
}
void FilmGeometry::instance(uint32_t mesh,const Matrix4& model,Vector4 tint) {
  rt::core::PosedMesh p{};p.mesh=mesh;
  for(unsigned r=0;r<3;r++) for(unsigned c=0;c<4;c++) p.matrix[4*r+c]=model[c][r];
  p.tint={tint.x,tint.y,tint.z,1};poses.push_back(p);
}
void SceneExperiment::copyDepth(CinemaGpu& gpu,const Rc<DxvkImageView>& view) {
  const auto& info=view->image()->info();width=info.extent.width;height=info.extent.height;
  if(info.format!=VK_FORMAT_D32_SFLOAT) throw std::runtime_error("scene experiment requires D32 raster depth");
  if(!depth || depth->info().size!=VkDeviceSize(width)*height*4) {
    DxvkBufferCreateInfo b;b.size=VkDeviceSize(width)*height*4;b.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    b.stages=VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_HOST_BIT;b.access=VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_HOST_READ_BIT;
    depth=gpu.device->createBuffer(b,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  }
  gpu.afterExternalWrites();
  gpu.ctx->copyImageToBuffer(depth,0,0,0,VK_FORMAT_D32_SFLOAT,view->image(),{VK_IMAGE_ASPECT_DEPTH_BIT,0,0,1},{},info.extent);
}
void SceneExperiment::finish(CinemaGpu& gpu,const std::function<void()>& settle,const Look& look,uint32_t frame) {
  if(!depth) throw std::runtime_error("no world raster depth");
  const auto prefix=std::string("scene_")+std::to_string(frame);
  const size_t n=size_t(width)*height;
  auto pix=static_cast<const float*>(depth->mapPtr(0));
  std::ofstream raw(output/(prefix+".d32"),std::ios::binary);raw.exceptions(std::ios::failbit|std::ios::badbit);
  raw.write(reinterpret_cast<const char*>(pix),n*4);raw.close();
  if(!ray) return;
  using Clock=std::chrono::steady_clock;
  auto localCommitted=[&]{
    const auto heaps=gpu.device->adapter()->getMemoryHeapInfo();
    uint64_t total=0;
    for(uint32_t i=0;i<heaps.heapCount;++i) if(heaps.heaps[i].heapFlags&VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)total+=heaps.heaps[i].memoryCommitted;
    return total;
  };
  uint64_t before=localCommitted();
  size_t changed=0,maskedPoses=0,perforated=0;
  for(size_t i=0;i<poses.size();++i){
    changed+=!previous.empty() && previous.at(i).matrix!=poses[i].matrix;
    maskedPoses+=source.meshes.at(poses[i].mesh).masked;perforated+=canReject.at(poses[i].mesh);
  }
  previous=poses;
  auto start=Clock::now();
  bool cold=!query;
  if(cold) query=rt::core::IndexedQuery::create(*ray,source,uint32_t(poses.size()),width,height);
  auto f=depthCamera(look.u,width,height);
  rt::DxvkRecording recorder(*gpu.ctx);
  auto staged=Clock::now();
  auto slice=depth->getSliceInfo();
  query->record(recorder,poses,{slice.buffer,slice.offset},f);
  auto recorded=Clock::now();auto during=localCommitted();settle();
  if(!gpu.device->waitForResourceRetirementUntil([&]{return query->retired();},Clock::now()+std::chrono::seconds(8)))
    throw std::runtime_error("sun query completion did not retire");
  auto result=query->read();
  double elapsed=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
  std::vector<uint32_t> candidates;
  std::vector<uint8_t> rgba(n*4,255);size_t opaque=0,masked=0;
  for(size_t i=0;i<n;++i){
    uint32_t v=result.pixels[i];auto c=rgba.data()+4*i;
    if(v>>31){c[0]=220;c[1]=128;c[2]=64;continue;}
    opaque+=bool(v&0x20000000);masked+=bool(v&0x40000000); candidates.push_back(v&0x1fffffff);
    c[0]=c[1]=c[2]=(v&0x40000000)?0:255;
  }
  if(candidates.empty()) throw std::runtime_error("empty sun workload");
  writePng(output/(prefix+"_sun.png"),width,height,rgba.data());
  std::sort(candidates.begin(),candidates.end());
  auto q=[&](double p){return candidates[size_t(std::ceil(p*candidates.size()))-1];};
  std::ofstream log(output/(prefix+".json"));log.exceptions(std::ios::failbit|std::ios::badbit);
  log<<std::setprecision(10)<<"{\"frame\":"<<frame<<",\"time\":"<<look.u.eyeTime.w<<",\"cold\":"<<int(cold)
     <<",\"meshes\":"<<source.meshes.size()<<",\"placements\":"<<poses.size()<<",\"rays\":"<<candidates.size()
     <<",\"changed_transforms\":"<<changed<<",\"mask_placements\":"<<maskedPoses<<",\"potential_alpha_hole_placements\":"<<perforated
     <<",\"local_heap_before_recorded_retired\":["<<before<<','<<during<<','<<localCommitted()<<']'
     <<",\"depth_readback_bytes\":"<<n*4
     <<",\"blocked_opaque\":"<<opaque<<",\"blocked_cutout\":"<<masked<<",\"sun\":["<<f.sun[0]<<','<<f.sun[1]<<','<<f.sun[2]
     <<"],\"candidate_p50_p95_p99_max\":["<<q(.5)<<','<<q(.95)<<','<<q(.99)<<','<<candidates.back()<<']'
     <<",\"setup_ms\":"<<std::chrono::duration<double,std::milli>(staged-start).count()
     <<",\"record_ms\":"<<std::chrono::duration<double,std::milli>(recorded-staged).count()
     <<",\"rt_wall_ms\":"<<elapsed<<",\"peak\":"<<result.peak<<",\"steady\":"<<result.steady
     <<",\"scratch_build\":"<<result.buildScratch<<",\"scratch_update\":"<<result.updateScratch;
  auto times=[&](const char* name,const auto& t){log<<",\""<<name<<"\":["<<t[0]<<','<<t[1]<<','<<t[2]<<','<<t[3]<<','<<t[4]<<']';};
  times("gpu_ms",result.gpuMs);times("cpu_ms",result.cpuMs);
  log<<",\"resources\":"<<result.resources;
  if(frame==2) writeSceneReference(log,source,poses,look,width,height,pix,result);
  log<<'}';
}
}
