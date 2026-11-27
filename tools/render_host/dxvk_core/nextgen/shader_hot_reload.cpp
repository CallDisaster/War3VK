#include "shader_hot_reload.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <functional>
#include <fstream>
#include <sstream>

namespace warvk::cinema {
using namespace dxvk;
ShaderInterface reflectShader(const uint32_t* w,size_t n,bool signatureOnly) {
  if (n < 5 || w[0]!=0x07230203 || w[3]>1000000) throw std::runtime_error("invalid SPIR-V header");
  struct Id { uint16_t op=0; std::vector<uint32_t> data; int binding=-1, set=0, location=-1;
              std::map<std::pair<uint32_t,uint32_t>,uint32_t> members; };
  std::vector<Id> ids(w[3]); std::vector<std::string> signature;
  ShaderInterface result;
  for (size_t i=5;i<n;) {
    auto op=w[i]&65535, len=w[i]>>16;
    if (!len || i+len>n) throw std::runtime_error("invalid SPIR-V instruction");
    auto p=w+i;
    if (op>=spv::OpTypeBool && op<=spv::OpTypePointer && len>=2) {
      auto& id=ids.at(p[1]); id.op=op; id.data.assign(p+2,p+len);
    } else if (op==spv::OpDecorate && len>=4) {
      auto& id=ids.at(p[1]);
      if (p[2]==spv::DecorationBinding) id.binding=p[3];
      if (p[2]==spv::DecorationDescriptorSet) id.set=p[3];
      if (p[2]==spv::DecorationLocation) id.location=p[3];
      if (p[2]==spv::DecorationArrayStride) id.members[{0,p[2]}]=p[3];
    } else if (op==spv::OpMemberDecorate && len>=4) {
      ids.at(p[1]).members[{p[2],p[3]}]=len>4?p[4]:0;
    } else if ((op==spv::OpVariable || op==spv::OpConstant) && len>=4) {
      auto& id=ids.at(p[2]); id.op=op; id.data={p[1],p[3]};
    } else if (op==spv::OpExecutionMode && len==6 && p[2]==spv::ExecutionModeLocalSize) {
      signature.push_back("groups"+std::to_string(p[3])+","+std::to_string(p[4])+","+std::to_string(p[5]));
    } else if (op==spv::OpEntryPoint && len>=4) {
      signature.push_back("stage"+std::to_string(p[1]));
      result.stage=VkShaderStageFlagBits(1u<<p[1]);
    }
    i+=len;
  }
  std::function<std::string(uint32_t,unsigned)> type=[&](uint32_t i,unsigned depth){
    if (depth>24) throw std::runtime_error("recursive shader interface");
    auto& id=ids.at(i); auto op=id.op; std::ostringstream out; out<<op<<'(';
    for (size_t j=0;j<id.data.size();++j) {
      bool ref=op==spv::OpTypeStruct || op==spv::OpTypeArray || op==spv::OpTypeRuntimeArray || (op==spv::OpTypePointer && j==1) ||
          (!j && (op==spv::OpTypeVector || op==spv::OpTypeMatrix || op==spv::OpTypeImage || op==spv::OpTypeSampledImage || op==spv::OpConstant));
      out<<(ref ? type(id.data[j],depth+1) : std::to_string(id.data[j]))<<',';
    }
    for (auto [k,v]:id.members) out<<k.first<<'.'<<k.second<<'='<<v<<',';
    out<<')'; return out.str();
  };
  for (const auto& id:ids) if (id.op==spv::OpVariable && (id.binding>=0 || id.location>=0 || id.data.at(1)==spv::StorageClassPushConstant)) {
    auto pointer=id.data.at(0), storage=id.data.at(1);
    signature.push_back(std::to_string(storage)+":"+std::to_string(id.set)+":"+std::to_string(id.binding)+":"+std::to_string(id.location)+":"+type(pointer,0));
    if (signatureOnly || id.binding<0) continue;
    const auto& target=ids.at(ids.at(pointer).data.at(1));
    DxvkBindingInfo b; b.binding=id.binding; b.resourceIndex=64+id.binding;
    if (id.set==1 && id.binding==15 && target.op==spv::OpTypeRuntimeArray && ids.at(target.data.at(0)).op==spv::OpTypeSampler) {
      result.samplerHeap=true; b.binding=0; b.descriptorType=VK_DESCRIPTOR_TYPE_SAMPLER;
      b.flags.set(DxvkDescriptorFlag::PushData); b.blockOffset=0;
    } else if (id.set || id.binding>=32) throw std::runtime_error("unsupported cinema descriptor");
    else if (target.op==spv::OpTypeStruct && storage==spv::StorageClassUniform) {
      b.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; b.flags.set(DxvkDescriptorFlag::UniformBuffer); b.access=VK_ACCESS_UNIFORM_READ_BIT;
    } else if (target.op==spv::OpTypeImage && !target.data.at(4)
            && (!target.data.at(3) || (target.data.at(1)==spv::Dim2D && target.data.at(5)==1))) {
      b.viewType=target.data.at(1)==spv::Dim3D?VK_IMAGE_VIEW_TYPE_3D:VK_IMAGE_VIEW_TYPE_2D;
      if(target.data.at(3))b.viewType=VK_IMAGE_VIEW_TYPE_2D_ARRAY;
      bool write=target.data.at(5)==2;
      b.descriptorType=write?VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
      b.access=write?VK_ACCESS_SHADER_WRITE_BIT:VK_ACCESS_SHADER_READ_BIT;
    } else throw std::runtime_error("unsupported cinema descriptor type");
    result.bindings.push_back(b);
  }
  std::sort(signature.begin(),signature.end());
  for (auto& s:signature) result.signature+=s+'\n';
  return result;
}
Rc<DxvkShader> ShaderLibrary::create(const char* name,const uint32_t* code,size_t count,const ShaderInterface& layout) {
  DxvkSpirvShaderCreateInfo info; info.debugName=name; info.bindings=layout.bindings.data(); info.bindingCount=layout.bindings.size();
  if (layout.samplerHeap) {
    info.localPushData=DxvkPushDataBlock(layout.stage,0,4,4,1);
    info.samplerHeap=DxvkShaderBinding(layout.stage,1,15);
  }
  Rc<DxvkShader> shader=new DxvkSpirvShader(info,SpirvCodeBuffer(count,code)); m_device->registerShader(shader); return shader;
}
Rc<DxvkShader> ShaderLibrary::get(const char* name,const uint32_t* code,size_t count) {
  auto i=shaders.find(name); if (i!=shaders.end()) return i->second.shader;
  auto layout=reflectShader(code,count);
  auto shader=create(name,code,count,layout); shaders.emplace(name,Entry{shader,layout.signature}); return shader;
}
namespace {
struct Scratch {
  fs::path path;
  explicit Scratch(const fs::path& name):path(name){}
  ~Scratch(){DeleteFileW(path.c_str());}
};
std::vector<uint32_t> compile(const Config& c,const fs::path& src,bool water) {
  wchar_t tmp[MAX_PATH], file[MAX_PATH];
  if (!GetTempPathW(MAX_PATH,tmp) || !GetTempFileNameW(tmp,L"wvk",0,file)) throw std::runtime_error("shader temporary file");
  Scratch cleanup(file), input(std::wstring(file)+L".frag"), diagnostics(std::wstring(file)+L".log");
  fs::path exe=c.compiler;
  if (exe.empty()) if (auto sdk=_wgetenv(L"VULKAN_SDK")) {
    auto candidate=fs::path(sdk)/L"Bin/glslangValidator.exe"; if (fs::exists(candidate)) exe=candidate;
  }
  if (exe.empty()) exe=L"glslangValidator.exe";
  auto q=[](const fs::path& p){return L"\""+p.wstring()+L"\"";};
  auto compilerSource=src;
  std::wstring flags=L" -V --target-env vulkan1.3 -I"+q(src.parent_path());
  if (water) {
    const fs::path fixedDir=fs::path(WARVK_SHADER_SOURCE_DIR).parent_path().parent_path().parent_path()/"src/d3d9/shaders";
    auto stringFile=[](const fs::path& p){auto b=readBytes(p,4u<<20);return std::string(b.begin(),b.end());};
    auto original=stringFile(fixedDir/"d3d9_fixed_function_frag.frag"),source=stringFile(src);
    original.replace(original.find("void main()"),11,"void gameFixedFunction()");
    source.replace(source.find("@FIXED_FUNCTION@"),16,original);
    std::ofstream composed(input.path,std::ios::binary);composed.exceptions(std::ios::badbit|std::ios::failbit);
    composed<<source;composed.close();compilerSource=input.path;
    flags+=L" -DWARVK_CINEMATIC_SKY=1 -I"+q(fixedDir);
  }
  std::wstring cmd=q(exe)+flags+L" "+q(compilerSource)+L" -o "+q(file);
  STARTUPINFOW si{}; si.cb=sizeof(si); si.dwFlags=STARTF_USESTDHANDLES;
  SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
  HANDLE log=CreateFileW(diagnostics.path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,nullptr);
  if (log==INVALID_HANDLE_VALUE) throw std::runtime_error("shader diagnostic file");
  si.hStdOutput=si.hStdError=log;
  PROCESS_INFORMATION pi{};
  bool started=CreateProcessW(nullptr,cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi);
  CloseHandle(log);
  if (!started)
    throw std::runtime_error("cannot start glslangValidator");
  CloseHandle(pi.hThread);
  if (WaitForSingleObject(pi.hProcess,30000)!=WAIT_OBJECT_0) { TerminateProcess(pi.hProcess,1); WaitForSingleObject(pi.hProcess,5000); }
  DWORD code=1; GetExitCodeProcess(pi.hProcess,&code); CloseHandle(pi.hProcess);
  if (code) {
    std::ifstream in(diagnostics.path,std::ios::binary);std::array<char,8192> message{};
    in.read(message.data(),message.size()-1);
    throw std::runtime_error(std::string("glslangValidator: ")+message.data());
  }
  auto bytes=readBytes(file,16<<20);
  if (bytes.size()%4) throw std::runtime_error("truncated SPIR-V");
  std::vector<uint32_t> words(bytes.size()/4); std::memcpy(words.data(),bytes.data(),bytes.size()); return words;
}
}
Rc<DxvkShader> ShaderLibrary::getWater(const uint32_t* code,size_t words,WaterFactory factory) {
  const char* name="war3_water_in_place.frag.in";
  auto i=shaders.find(name);
  if (i!=shaders.end()) return i->second.shader;
  auto shader=factory(code,words);
  shaders.emplace(name,Entry{shader,reflectShader(code,words,true).signature,{},std::move(factory)});
  return shader;
}
void ShaderLibrary::poll(const Config& c) {
  if (!c.hot || Clock::now()<next) return;
  next=Clock::now()+std::chrono::milliseconds(250);
  std::error_code ec; std::map<fs::path,fs::file_time_type> observed;
  for (auto& f:fs::directory_iterator(c.shaderDir,ec))
    if (f.path().extension()==".glsl") observed.emplace(f.path(),f.last_write_time(ec));
  bool sharedChanged=!includes.empty() && includes!=observed; includes=std::move(observed);
  for (auto& [name,entry]:shaders) {
    auto src=c.shaderDir/fs::u8path(name); auto stamp=fs::last_write_time(src,ec);
    if (ec || (!sharedChanged && stamp==entry.stamp)) continue;
    bool first=entry.stamp==fs::file_time_type{}; entry.stamp=stamp;
    if (first && !sharedChanged) continue;
    try {
      auto words=compile(c,src,bool(entry.water)); auto layout=reflectShader(words.data(),words.size(),bool(entry.water));
      if (layout.signature!=entry.signature) throw std::runtime_error("shader interface changed");
      entry.shader=entry.water?entry.water(words.data(),words.size()):create(name.c_str(),words.data(),words.size(),layout);
      ++m_revision;
      std::fprintf(stderr,"Cinema reloaded %s\n",name.c_str());
    } catch (const std::exception& e) { std::fprintf(stderr,"Cinema retained %s: %s\n",name.c_str(),e.what()); }
  }
}
}
