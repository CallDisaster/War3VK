#include "wic_image_io.h"
#include <windows.h>
#include <wincodec.h>
#include <stdexcept>
#include <chrono>
#include <atomic>

namespace warvk::cinema {
namespace {
void check(HRESULT hr,const char* action) {
  if (FAILED(hr)) throw std::runtime_error(std::string(action)+" HRESULT "+std::to_string(uint32_t(hr)));
}
template<class T> struct ComPtr {
  T* p=nullptr; ~ComPtr(){if(p) p->Release();}
  T* operator->() const {return p;}
};
// WIC compresses directly into the filename-backed stream. Wrap that same stream
// only during measurement so disk calls inside WritePixels/Commit are counted.
class TimedStream final : public IStream {
  std::atomic<ULONG> refs{1};
  IStream* file;
  PngTiming& timing;
  template<class F> HRESULT measured(F operation) {
    const auto begin = std::chrono::steady_clock::now();
    const HRESULT result = operation();
    timing.streamMs += std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    return result;
  }
public:
  TimedStream(IStream* stream, PngTiming& times) : file(stream), timing(times) { file->AddRef(); }
  ~TimedStream() { file->Release(); }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (iid != IID_IUnknown && iid != IID_IStream && iid != IID_ISequentialStream) return E_NOINTERFACE;
    *object = static_cast<IStream*>(this);
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
  ULONG STDMETHODCALLTYPE Release() override { ULONG n = --refs; if (!n) delete this; return n; }
  HRESULT STDMETHODCALLTYPE Read(void* p,ULONG n,ULONG* read) override { return file->Read(p,n,read); }
  HRESULT STDMETHODCALLTYPE Write(const void* p,ULONG n,ULONG* wrote) override {
    return measured([&]{return file->Write(p,n,wrote);});
  }
  HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER pos,DWORD way,ULARGE_INTEGER* end) override {
    return measured([&]{return file->Seek(pos,way,end);});
  }
  HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER n) override { return measured([&]{return file->SetSize(n);}); }
  HRESULT STDMETHODCALLTYPE Commit(DWORD flags) override { return measured([&]{return file->Commit(flags);}); }
  HRESULT STDMETHODCALLTYPE Revert() override { return file->Revert(); }
  HRESULT STDMETHODCALLTYPE Stat(STATSTG* st,DWORD flags) override { return file->Stat(st,flags); }
  HRESULT STDMETHODCALLTYPE CopyTo(IStream* dest,ULARGE_INTEGER n,ULARGE_INTEGER* r,ULARGE_INTEGER* w) override {
    return file->CopyTo(dest,n,r,w);
  }
  HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER a,ULARGE_INTEGER b,DWORD f) override { return file->LockRegion(a,b,f); }
  HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER a,ULARGE_INTEGER b,DWORD f) override { return file->UnlockRegion(a,b,f); }
  HRESULT STDMETHODCALLTYPE Clone(IStream** clone) override {
    if (!clone) return E_POINTER;
    ComPtr<IStream> underlying;
    const HRESULT hr=file->Clone(&underlying.p);
    if (FAILED(hr)) return hr;
    *clone=new (std::nothrow) TimedStream(underlying.p,timing);
    return *clone ? S_OK : E_OUTOFMEMORY;
  }
};
struct Apartment {
  HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
  Apartment(){if(hr!=RPC_E_CHANGED_MODE) check(hr,"COM init");}
  ~Apartment(){if(SUCCEEDED(hr)) CoUninitialize();}
};
struct Wic {
  Apartment apartment;
  ComPtr<IWICImagingFactory> factory;
  Wic(){check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory.p)),"WIC factory");}
};
uint32_t size(uint32_t w,uint32_t h) {
  if (!w || !h || w>16384 || h>16384 || uint64_t(w)*h>67108864) throw std::runtime_error("WIC extent outside bounds");
  return w*h*4;
}
}
Pixels decodeImage(const std::vector<uint8_t>& data) {
  if (data.empty() || data.size()>UINT32_MAX) throw std::runtime_error("invalid image payload");
  Wic ctx; ComPtr<IWICStream> stream; check(ctx.factory->CreateStream(&stream.p),"WIC stream");
  check(stream->InitializeFromMemory(const_cast<BYTE*>(data.data()),DWORD(data.size())),"WIC memory stream");
  ComPtr<IWICBitmapDecoder> decoder;
  check(ctx.factory->CreateDecoderFromStream(stream.p,nullptr,WICDecodeMetadataCacheOnDemand,&decoder.p),"decode texture");
  ComPtr<IWICBitmapFrameDecode> frame; check(decoder->GetFrame(0,&frame.p),"decode frame");
  Pixels out; check(frame->GetSize(&out.width,&out.height),"decode dimensions");
  out.bgra.resize(size(out.width,out.height));
  ComPtr<IWICFormatConverter> converter; check(ctx.factory->CreateFormatConverter(&converter.p),"WIC converter");
  check(converter->Initialize(frame.p,GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom),"convert BGRA");
  check(converter->CopyPixels(nullptr,out.width*4,UINT(out.bgra.size()),out.bgra.data()),"copy BGRA");
  return out;
}
void writePng(const std::filesystem::path& path,uint32_t w,uint32_t h,const uint8_t* bgra,PngTiming* timing) {
  auto bytes=size(w,h);
  Wic ctx; ComPtr<IWICStream> stream; check(ctx.factory->CreateStream(&stream.p),"PNG stream");
  check(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE),"open PNG");
  auto encode=[&](IStream* output) {
    ComPtr<IWICBitmapEncoder> enc; check(ctx.factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&enc.p),"PNG encoder");
    check(enc->Initialize(output,WICBitmapEncoderNoCache),"PNG stream init");
    ComPtr<IWICBitmapFrameEncode> frame; check(enc->CreateNewFrame(&frame.p,nullptr),"PNG frame");
    check(frame->Initialize(nullptr),"PNG init"); check(frame->SetSize(w,h),"PNG size");
    WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA; check(frame->SetPixelFormat(&format),"PNG format");
    if (format!=GUID_WICPixelFormat32bppBGRA) throw std::runtime_error("WIC changed BGRA format");
    check(frame->WritePixels(h,w*4,bytes,const_cast<BYTE*>(bgra)),"PNG write");
    check(frame->Commit(),"PNG frame commit"); check(enc->Commit(),"PNG commit");
  };
  if (timing) {
    ComPtr<IStream> measured;
    measured.p=new TimedStream(stream.p,*timing);
    encode(measured.p);
  } else encode(stream.p);
}
}
