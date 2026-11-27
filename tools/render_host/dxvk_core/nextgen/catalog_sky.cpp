#include "catalog_sky.h"
#include "zodiacal_light.h"
#include <warvk_catalog_dome.h>
#include <warvk_catalog_starlight.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <vector>

namespace warvk::cinema {
namespace {
constexpr double pi=3.14159265358979323846,rad=pi/180;
struct Star {uint32_t hr;float ra,dec,dra,ddec,r,g,b;};
static_assert(sizeof(Star)==32);
struct V {double x,y,z;};
V rotZ(V v,double a){return {cos(a)*v.x-sin(a)*v.y,sin(a)*v.x+cos(a)*v.y,v.z};}
V rotY(V v,double a){return {cos(a)*v.x+sin(a)*v.z,v.y,-sin(a)*v.x+cos(a)*v.z};}
// IAU 1976, inverse of J2000 -> mean equator and equinox of date.
V j2000(V v,double year){
  double t=(year-2000)/100,as=rad/3600;
  double zeta=((.017998*t+.30188)*t+2306.2181)*t*as;
  double z=((.018203*t+1.09468)*t+2306.2181)*t*as;
  double theta=((- .041833*t-.42665)*t+2004.3109)*t*as;
  return rotZ(rotY(rotZ(v,-z),theta),-zeta);
}
V equatorial(const CatalogSettings& s,V world){
  double n=s.north*rad,lat=s.latitude*rad;
  double north=cos(n)*world.x+sin(n)*world.y,east=sin(n)*world.x-cos(n)*world.y;
  return j2000(rotZ({cos(lat)*world.z-sin(lat)*north,east,sin(lat)*world.z+cos(lat)*north},
                    s.sidereal*15*rad),s.epoch);
}
void upload(CinemaGpu& gpu,Image& target,VkFormat fmt,const void* bytes,size_t length,
            uint32_t width,uint32_t rows,uint32_t y=0){
  auto staging=gpu.buffer(bytes,length,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
  gpu.ctx->copyBufferToImage(target.image,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{0,int32_t(y),0},
       {width,rows,1},staging,0,0,0,fmt);
}
std::ifstream open(const fs::path& path,const char* magic){
  std::ifstream f(path,std::ios::binary);f.exceptions(std::ios::badbit|std::ios::failbit);
  char tag[8];f.read(tag,8);
  if(std::memcmp(tag,magic,8))throw std::runtime_error("invalid converted sky file: "+path.string());
  return f;
}
Image loadImage(CinemaGpu& gpu,const fs::path& path,bool figures){
  auto file=open(path,figures?"WVKFIG01":"WVKSKY01");
  uint32_t size[2];file.read(reinterpret_cast<char*>(size),8);
  auto w=size[0],h=size[1],stride=figures?1u:8u;
  if(w<1024 || w>16384 || h!=w/2 || (w&(w-1)) ||
     fs::file_size(path)!=16+uint64_t(w)*h*stride)throw std::runtime_error("invalid night atlas dimensions");
  auto format=figures?VK_FORMAT_R8_UNORM:VK_FORMAT_R16G16B16A16_SFLOAT;
  uint32_t levels=1;
  if(!figures)for(auto d=w;d>1;d/=2)++levels;
  auto im=gpu.image({w,h,1},format,VK_IMAGE_USAGE_TRANSFER_SRC_BIT,false,levels);
  std::vector<char> block(size_t(w)*64*stride);
  for(uint32_t y=0;y<h;y+=64){
    file.read(block.data(),block.size());
    upload(gpu,im,format,block.data(),block.size(),w,64,y);
  }
  if(levels>1)gpu.ctx->generateMipmaps(im.sampled,VK_FILTER_LINEAR);
  return im;
}
}
struct CatalogImages {
  fs::path path;
  Image atlas,figures,cells,points,dust;
  std::vector<Star> stars;
  std::vector<Vector4> positions;
  float epoch=-1;
  CatalogImages(CinemaGpu& gpu,const fs::path& p):path(p){
    atlas=loadImage(gpu,p,false);
    auto related=p;figures=loadImage(gpu,related.replace_extension(".figures"),true);
    auto file=open(related.replace_extension(".stars"),"WVKSTR01");
    uint32_t count;file.read(reinterpret_cast<char*>(&count),4);
    if(!count || count>10000 || fs::file_size(related)!=12+sizeof(Star)*count)
      throw std::runtime_error("invalid BSC5 record count");
    stars.resize(count);file.read(reinterpret_cast<char*>(stars.data()),count*sizeof(Star));
    constexpr int w=128,h=64;
    std::vector<float> column(w*h);
    const double pole=dustColumn(0.,1.);
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)
      column[y*w+x]=float(dustColumn(std::cos(pi*x/(w-1)),double(y)/(h-1))/pole);
    dust=gpu.image({w,h,1},VK_FORMAT_R32_SFLOAT);
    upload(gpu,dust,VK_FORMAT_R32_SFLOAT,column.data(),column.size()*sizeof(float),w,h);
  }
  void atEpoch(CinemaGpu& gpu,float year){
    if(year==epoch)return;
    // Two-degree guard around each 1-degree lookup cell includes every source
    // that can contribute to the pixel PSF at the film and environment resolutions.
    constexpr int width=360,height=180;
    std::vector<std::vector<uint32_t>> bins(width*height);
    positions.clear();
    positions.reserve(stars.size());
    for(const Star& s:stars){
      double ra=s.ra+(year-2000)*s.dra,dec=s.dec+(year-2000)*s.ddec;
      V v{cos(ra)*cos(dec),sin(ra)*cos(dec),sin(dec)};
      ra=atan2(v.y,v.x)/rad;if(ra<0)ra+=360;
      dec=asin(std::clamp(v.z,-1.,1.))/rad;
      int cx=int(ra)%width,cy=std::clamp(int(dec+90),0,179);
      int span=std::min(180,int(ceil(2/std::max(.005,cos(std::min(90.,abs(dec)+2)*rad)))));
      uint32_t index=positions.size();
      positions.emplace_back(float(v.x),float(v.y),float(v.z),0);
      for(int y=std::max(0,cy-2);y<=std::min(height-1,cy+2);++y)
        for(int dx=-span;dx<=std::min(span,359-span);++dx)
          bins[y*width+(cx+dx+width)%width].push_back(index);
    }
    std::vector<std::array<float,2>> ranges;
    std::vector<Vector4> entries;
    for(const auto& bin:bins){
      ranges.push_back({float(entries.size()),float(bin.size())});
      for(auto id:bin){
        const auto& s=stars[id];
        entries.push_back(positions[id]);entries.emplace_back(s.r,s.g,s.b,float(s.hr));
      }
    }
    constexpr uint32_t row=2048;
    uint32_t rows=(entries.size()+row-1)/row;entries.resize(size_t(row)*rows);
    points=gpu.image({row,rows,1},VK_FORMAT_R32G32B32A32_SFLOAT);
    cells=gpu.image({width,height,1},VK_FORMAT_R32G32_SFLOAT);
    upload(gpu,cells,VK_FORMAT_R32G32_SFLOAT,ranges.data(),ranges.size()*sizeof(ranges[0]),width,height);
    upload(gpu,points,VK_FORMAT_R32G32B32A32_SFLOAT,entries.data(),entries.size()*sizeof(Vector4),row,rows);
    epoch=year;
  }
};
void CatalogSky::bind(CinemaGpu& gpu) const {
  gpu.uniform(20,&uniform,sizeof(uniform));
  gpu.sample(16,assets->atlas.sampled);gpu.sample(17,assets->figures.sampled);
  gpu.sample(18,assets->cells.sampled);gpu.sample(19,assets->points.sampled);
  gpu.sample(21,assets->dust.sampled);gpu.sample(22,stellarSource.sampled);gpu.sample(23,columns.sampled);
}
bool CatalogSky::update(CinemaGpu& gpu,const CatalogSettings& s,const FrameUniform& frame,
                        const Image& clear,const Image& beam,const Image& pathColumns,const SpectralSettings& atmosphere,
                        const CatalogSky* other,uint64_t revision){
  bool fresh=!assets || assets->path!=s.atlas;
  if(fresh)assets=other && other->assets && other->assets->path==s.atlas?other->assets:std::make_shared<CatalogImages>(gpu,s.atlas);
  assets->atEpoch(gpu,s.epoch);
  auto x=equatorial(s,{1,0,0}),y=equatorial(s,{0,1,0}),z=equatorial(s,{0,0,1});
  uniform.toEquatorial[0]={float(x.x),float(y.x),float(z.x),0};
  uniform.toEquatorial[1]={float(x.y),float(y.y),float(z.y),0};
  uniform.toEquatorial[2]={float(x.z),float(y.z),float(z.z),0};
  uniform.airglow=s.airglow;
  uniform.emission={s.layerKm,s.halpha,s.intensity,s.psf};
  uniform.look={s.saturation,float(s.figures),s.contrast,float(s.pointSources)};
  uniform.background={s.zodiacalPoleS10,s.scatteredStarlightScale,atmosphere.layer.y,atmosphere.camera.w};
  if(fresh || previous.brightFlux.w!=s.epoch || previous.toEquatorial[0].z!=uniform.toEquatorial[0].z
      || previous.toEquatorial[1].z!=uniform.toEquatorial[1].z || previous.toEquatorial[2].z!=uniform.toEquatorial[2].z){
    V flux{};
    for(size_t i=0;i<assets->stars.size();i++){
      const auto& v=assets->positions[i];
      if(v.x*z.x+v.y*z.y+v.z*z.z<=0)continue;
      const auto& star=assets->stars[i];
      flux.x+=star.r;flux.y+=star.g;flux.z+=star.b;
    }
    uniform.brightFlux={float(flux.x/(4*pi)),float(flux.y/(4*pi)),float(flux.z/(4*pi)),s.epoch};
  }
  columns=pathColumns;
  // Keep this directional map shared by all existing sky consumers. At the
  // raster camera the fragment variant integrates the stars over the actual pixel.
  if(!fresh && lastRevision==revision && !std::memcmp(&uniform,&previous,sizeof(uniform)))return false;
  previous=uniform;lastRevision=revision;
  if(!dome.image){
    stellarSource=gpu.image({1,1,1},VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT);
    dome=gpu.image({4096,2048,1},VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT,false,7);
    auto level=[&](uint32_t mip){
      DxvkImageViewKey k{};
      k.format=VK_FORMAT_R32G32B32A32_SFLOAT;k.usage=VK_IMAGE_USAGE_SAMPLED_BIT;
      k.mipIndex=mip;k.mipCount=1;k.layerCount=1;k.layout=VK_IMAGE_LAYOUT_GENERAL;
      k.viewType=VK_IMAGE_VIEW_TYPE_2D;k.aspects=VK_IMAGE_ASPECT_COLOR_BIT;
      return dome.image->createView(k);
    };
    // Match the angular footprint of the receiving grid. A point moving
    // through a single diffuse quadrature direction must not light a cloud bank.
    diffuse=level(6);       // 64 x 32, for hemisphere integrals
    environment=level(3);   // 512 x 256, for the RT environment camera
  }
  bind(gpu);
  gpu.store(8,stellarSource);
  gpu.dispatch(gpu.shaders.get("warvk_catalog_starlight.comp",warvk_catalog_starlight,std::size(warvk_catalog_starlight)),{1,1,1});
  gpu.sample(22,stellarSource.sampled);
  gpu.sample(4,beam.sampled);gpu.sample(6,clear.sampled);gpu.store(8,dome);
  gpu.dispatch(gpu.shaders.get("warvk_catalog_dome.comp",warvk_catalog_dome,std::size(warvk_catalog_dome)),{512,256,1});
  gpu.ctx->generateMipmaps(dome.sampled,VK_FILTER_LINEAR);
  return true;
}
}

