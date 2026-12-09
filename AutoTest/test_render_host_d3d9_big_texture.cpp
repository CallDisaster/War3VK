// Textures above the stock game's 1024 through the x64 proxy (12-09: a KK
// lobby whose interface art exceeded the proxy's old 1024 limit drew black).
// A 4096 A8R8G8B8 mip chain is uploaded, drawn, patched and read back texel by
// texel; a 2048 DXT1 chain is uploaded and read back byte by byte, down to its
// 2x2 and 1x1 levels. With the host's default keep limit
// (WARVK_D3D9_HOST_TEXTURE_KEEP_MAX=1024) neither texture has a host copy, so
// every x86 restore of them comes back from the GPU image. Same public COM
// calls in --reference mode. Built like test_render_host_d3d9_backing.cpp.
// Since 12-09 also: a 2048x1152 chain with only level 0 uploaded, and a texture
// never uploaded at all, both draw (the latter as zero texels).
#define wmain ExistingD3D9FixtureMain
#include "test_render_host_d3d9_parent.cpp"
#undef wmain
#include "../tools/render_host/process_memory_probe.h"
#include <vector>
namespace {
namespace lab=warvk::host::lab;
constexpr UINT Extent=4096,Levels=13,BlockExtent=2048,BlockLevels=12,PatchTexels=16;
constexpr UINT PartialWidth=2048,PartialHeight=1152,PartialLevels=12;
constexpr DWORD ClearColor=0xff101820u,PatchColor=0xff22ee44u;
// Point-sampled solid level 0; u=v=.75 is far from every patch texel.
constexpr float Far=.75f,Patch=8.5f/Extent;
unsigned images=0,pixelChecks=0;uint64_t texelChecks=0,blockBytesChecked=0,pixelHash=FnvOffset;
struct Screen {float x,y,z,w;DWORD color;float u,v;};
struct Sample {const char* name;lab::ProcessMemory memory;};
std::vector<Sample> samples;
DWORD Color(UINT level){return 0xff000000u|((60+level*13)<<16)|((200-level*11)<<8)|(30+level*7);}
// DXT1 blocks are only read back, never sampled: any bytes are valid blocks.
uint8_t BlockByte(UINT level,uint32_t offset){
  uint32_t x=offset*2654435761u^(level*0x9e3779b9u);x^=x>>15;x*=0x2c1b3c6du;x^=x>>12;return uint8_t(x);
}
UINT Blocks(UINT side){return side<4?1:side/4;}
void Probe(const char* name){
  const auto memory=lab::ProbeOwnProcessMemory();Require(memory.valid,"own process memory sample");
  samples.push_back({name,memory});
}
void Quad(Screen* v,float x0,float x1,float uv){
  const Screen q[6]={{x0,0,.5f,1,0xffffffff,uv,uv},{x1,0,.5f,1,0xffffffff,uv,uv},{x1,64,.5f,1,0xffffffff,uv,uv},
    {x0,0,.5f,1,0xffffffff,uv,uv},{x1,64,.5f,1,0xffffffff,uv,uv},{x0,64,.5f,1,0xffffffff,uv,uv}};
  std::memcpy(v,q,sizeof(q));
}
void Geometry(Owner& o,float left,float right){
  void* data=nullptr;Check(o.vb->Lock(0,0,&data,0),"geometry lock");
  auto* v=static_cast<Screen*>(data);Quad(v,0,32,left);Quad(v+6,32,64,right);Check(o.vb->Unlock(),"geometry upload");
}
template<class Expected> void Image(Owner& o,Expected expected){
  Check(o.device->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,ClearColor,1,0),"image clear");
  Check(o.device->BeginScene(),"image begin");Check(o.device->DrawPrimitive(D3DPT_TRIANGLELIST,0,4),"image draw");
  Check(o.device->EndScene(),"image end");
  Check(o.device->GetRenderTargetData(o.target.get(),o.readback.get()),"image readback");
  D3DLOCKED_RECT lock{};Check(o.readback->LockRect(&lock,nullptr,D3DLOCK_READONLY),"image readback lock");
  unsigned failures=0;
  for(UINT y=0;y<64;++y)for(UINT x=0;x<64;++x){
    DWORD actual=0;std::memcpy(&actual,static_cast<const uint8_t*>(lock.pBits)+y*lock.Pitch+x*4,4);
    const DWORD want=expected(x,y);++pixelChecks;pixelHash=Hash(&actual,4,pixelHash);
    if(actual!=want){
      if(failures<4)std::fprintf(stderr,"big-texture image=%u x=%u y=%u actual=%08lx expected=%08lx\n",images,x,y,actual,want);
      ++failures;
    }
  }
  Check(o.readback->UnlockRect(),"image readback unlock");++images;Require(!failures,"big-texture image mismatch");
}
// A whole A8R8G8B8 level read-only: every texel against the expected colour.
template<class Expected> void CheckLevel(IDirect3DTexture9* t,UINT level,Expected expected){
  const UINT side=Extent>>level;D3DLOCKED_RECT lock{};
  Check(t->LockRect(level,&lock,nullptr,D3DLOCK_READONLY),"big-texture readonly relock");
  unsigned failures=0;
  for(UINT y=0;y<side;++y)for(UINT x=0;x<side;++x){DWORD value=0;
    std::memcpy(&value,static_cast<const uint8_t*>(lock.pBits)+y*lock.Pitch+x*4,4);++texelChecks;
    if(value!=expected(x,y)){
      if(failures<4)std::fprintf(stderr,"big-texture level=%u x=%u y=%u texel=%08lx expected=%08lx\n",level,x,y,value,expected(x,y));
      ++failures;
    }
  }
  Check(t->UnlockRect(level),"big-texture readonly unlock");Require(!failures,"big-texture readonly texel");
}
void Run(Owner& o){
  o.stage="big-geometry";
  const DWORD fvf=D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1;
  Check(o.device->CreateVertexBuffer(12*sizeof(Screen),D3DUSAGE_WRITEONLY,fvf,D3DPOOL_DEFAULT,o.vb.put(),nullptr),"big VB");
  Check(o.device->CreateOffscreenPlainSurface(64,64,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,o.readback.put(),nullptr),"big readback");
  Check(o.device->SetStreamSource(0,o.vb.get(),0,sizeof(Screen)),"big stream");Check(o.device->SetFVF(fvf),"big FVF");
  Check(o.device->SetRenderState(D3DRS_LIGHTING,FALSE),"big unlit");
  Check(o.device->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1),"big color select");
  Check(o.device->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE),"big color argument");
  Check(o.device->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1),"big alpha select");
  Check(o.device->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE),"big alpha argument");
  Check(o.device->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE),"big no UV transform");
  D3DCAPS9 caps{};Check(o.device->GetDeviceCaps(&caps),"big caps");
  Require(caps.MaxTextureWidth>=Extent&&caps.MaxTextureHeight>=Extent,"caps admit the big extent");
  Probe("device");
  o.stage="big-upload";
  Com<IDirect3DTexture9> color,blocks;
  Check(o.device->CreateTexture(Extent,Extent,0,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,color.put(),nullptr),"big texture");
  Require(color->GetLevelCount()==Levels,"big mip chain");
  for(UINT level=0;level<Levels;++level){
    const UINT side=Extent>>level;const DWORD value=Color(level);
    D3DLOCKED_RECT lock{};Check(color->LockRect(level,&lock,nullptr,0),"big level lock");
    Require(lock.Pitch>=int(side*4),"big level pitch");
    for(UINT y=0;y<side;++y){auto* row=reinterpret_cast<DWORD*>(static_cast<uint8_t*>(lock.pBits)+y*lock.Pitch);
      for(UINT x=0;x<side;++x)row[x]=value;}
    Check(color->UnlockRect(level),"big level upload");
  }
  Check(o.device->CreateTexture(BlockExtent,BlockExtent,0,0,D3DFMT_DXT1,D3DPOOL_MANAGED,blocks.put(),nullptr),"big DXT1 texture");
  Require(blocks->GetLevelCount()==BlockLevels,"big DXT1 mip chain");
  for(UINT level=0;level<BlockLevels;++level){
    const UINT side=BlockExtent>>level,rowBytes=Blocks(side)*8;
    D3DLOCKED_RECT lock{};Check(blocks->LockRect(level,&lock,nullptr,0),"big DXT1 lock");
    Require(lock.Pitch>=int(rowBytes),"big DXT1 pitch");
    for(UINT row=0;row<Blocks(side);++row)for(UINT b=0;b<rowBytes;++b)
      static_cast<uint8_t*>(lock.pBits)[row*lock.Pitch+b]=BlockByte(level,row*rowBytes+b);
    Check(blocks->UnlockRect(level),"big DXT1 upload");
  }
  Probe("uploaded");
  o.stage="big-draw";
  Check(o.device->SetTexture(0,color.get()),"big bind");Geometry(o,Far,Far);
  Image(o,[&](UINT,UINT){return Color(0);});
  Probe("drawn");
  // Whole-level lock, partial write: the rest of level 0 must come back as
  // uploaded, from the x86 copy or the host (its GPU image by default).
  o.stage="big-relock";
  D3DLOCKED_RECT lock{};Check(color->LockRect(0,&lock,nullptr,0),"big whole-level relock");
  for(UINT y=0;y<PatchTexels;++y)for(UINT x=0;x<PatchTexels;++x)
    std::memcpy(static_cast<uint8_t*>(lock.pBits)+y*lock.Pitch+x*4,&PatchColor,4);
  Check(color->UnlockRect(0),"big partial-write upload");
  Geometry(o,Far,Patch);Image(o,[&](UINT x,UINT){return x<32?Color(0):PatchColor;});
  CheckLevel(color.get(),0,[&](UINT x,UINT y){return (x<PatchTexels&&y<PatchTexels)?PatchColor:Color(0);});
  for(UINT level:{1u,Levels-2,Levels-1})CheckLevel(color.get(),level,[&](UINT,UINT){return Color(level);});
  o.stage="big-dxt1-readback";
  for(UINT level=0;level<BlockLevels;++level){
    const UINT side=BlockExtent>>level,rowBytes=Blocks(side)*8;unsigned failures=0;
    Check(blocks->LockRect(level,&lock,nullptr,D3DLOCK_READONLY),"big DXT1 readonly relock");
    for(UINT row=0;row<Blocks(side);++row)for(UINT b=0;b<rowBytes;++b){
      ++blockBytesChecked;
      if(static_cast<const uint8_t*>(lock.pBits)[row*lock.Pitch+b]!=BlockByte(level,row*rowBytes+b)&&failures++<4)
        std::fprintf(stderr,"big-texture DXT1 level=%u row=%u byte=%u differs\n",level,row,b);
    }
    Check(blocks->UnlockRect(level),"big DXT1 readonly unlock");Require(!failures,"big DXT1 readonly bytes");
  }
  // The untouched texture still draws as uploaded after all those reads.
  Geometry(o,Far,Far);Image(o,[&](UINT,UINT){return Color(0);});
  Probe("relocked");
  // Levels never uploaded read as zero and do not stop a draw (12-09: a KK
  // map's start screen sampled such textures; the proxy refused every draw).
  o.stage="big-partial-chain";
  Com<IDirect3DTexture9> partial,empty;
  Check(o.device->CreateTexture(PartialWidth,PartialHeight,0,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,partial.put(),nullptr),
    "partial-chain texture");
  Require(partial->GetLevelCount()==PartialLevels,"partial-chain mip chain");
  Check(partial->LockRect(0,&lock,nullptr,0),"partial-chain level 0 lock");
  for(UINT y=0;y<PartialHeight;++y){auto* row=reinterpret_cast<DWORD*>(static_cast<uint8_t*>(lock.pBits)+y*lock.Pitch);
    for(UINT x=0;x<PartialWidth;++x)row[x]=PatchColor;}
  Check(partial->UnlockRect(0),"partial-chain level 0 upload");
  Check(o.device->SetTexture(0,partial.get()),"partial-chain bind");Geometry(o,Far,Far);
  Image(o,[&](UINT,UINT){return PatchColor;});
  Check(o.device->CreateTexture(64,64,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,empty.put(),nullptr),"never-uploaded texture");
  Check(o.device->SetTexture(0,empty.get()),"never-uploaded bind");
  Image(o,[&](UINT,UINT){return DWORD(0);});
  Check(o.device->SetTexture(0,nullptr),"partial-chain unbind");partial.reset();empty.reset();
  Probe("partial");
  o.stage="big-release";
  Check(o.device->SetTexture(0,nullptr),"big unbind texture");
  Check(o.device->SetStreamSource(0,nullptr,0,0),"big unbind stream");
  color.reset();blocks.reset();o.vb.reset();o.readback.reset();
  Probe("released");
  o.back.reset();o.target.reset();
  Require(o.device.detach()->Release()==0,"big final device Release");
  Require(o.factory.detach()->Release()==0,"big final factory Release");
  Require(FreeLibrary(o.renderer)!=FALSE,"big renderer FreeLibrary");o.renderer=nullptr;
  o.window.stop();Probe("closed");
  o.normalTeardown=true;o.stage="complete";
}
}
int wmain(int argc,wchar_t** argv){
  Owner* owner=nullptr;
  try{
    owner=new Owner;owner->options=ParseOptions(argc,argv);
    Require(!owner->options.invalid&&!owner->options.present&&!owner->options.wsi,"big-texture workload is offscreen normal only");
    CreateDevice(*owner);Run(*owner);
    std::printf("{\"schema\":\"warvk-d3d9-big-texture-fixture/v1\",\"ok\":true,\"reference\":%s,\"extent\":%u,\"levels\":%u,"
      "\"blockExtent\":%u,\"blockLevels\":%u,\"images\":%u,\"pixelChecks\":%u,\"texelChecks\":%llu,\"blockBytesChecked\":%llu,"
      "\"pixelHash\":\"%016llx\",\"x86VulkanAbsent\":%s,\"normalTeardown\":true,\"samples\":[",
      JsonBool(owner->options.reference),Extent,Levels,BlockExtent,BlockLevels,images,pixelChecks,
      static_cast<unsigned long long>(texelChecks),static_cast<unsigned long long>(blockBytesChecked),
      static_cast<unsigned long long>(pixelHash),
      JsonBool(owner->parentVulkanAbsent&&GetModuleHandleW(L"vulkan-1.dll")==nullptr));
    for(size_t i=0;i<samples.size();++i){
      std::printf("%s{\"name\":\"%s\",\"memory\":",i?",":"",samples[i].name);lab::PrintProcessMemory(samples[i].memory);std::printf("}");
    }
    std::printf("],\"memoryMeasured\":true,\"gameTouched\":false}\n");std::fflush(stdout);
    delete owner;return 0;
  }catch(const std::exception& e){std::fprintf(stderr,"big-texture fixture failed stage=%s reason=%s\n",owner?owner->stage:"allocate",e.what());}
  ExitProcess(2);
}
