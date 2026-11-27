// No-game entry in the production host. Creates only two instances of a triangle.
#include "d3d9_backend.h"
#include "rt/ray_dxvk.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>

namespace warvk::rt {
namespace {
using host::dxvkcore::D3D9Backend;
void expect(bool passed, const char* message) { if (!passed) throw std::runtime_error(message); }
struct StockTriangle {
  struct Vertex { float x,y,z; uint32_t diffuse; };
  D3D9Backend::DrawState draw{};
  host::d9::FixedFunctionState fixed{};
  explicit StockTriangle(D3D9Backend& b) {
    const Vertex vertices[] = {{-.8f,-.8f,.5f,0xff18c04a},{0,.8f,.5f,0xff18c04a},{.8f,-.8f,.5f,0xff18c04a}};
    b.createBuffer(1,sizeof(vertices),false);
    b.uploadBuffer(1,0,reinterpret_cast<const uint8_t*>(vertices),sizeof(vertices));
    D3DVERTEXELEMENT9 declaration[] = {{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},
                                      {0,12,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0}};
    b.createDeclaration(1,declaration,2);
    draw.vertexBuffer = 1; draw.declaration = 1; draw.stride = sizeof(Vertex);
    draw.viewport = {0,0,64,64,0,1}; draw.numVertices = 3; draw.primitiveCount = 1;
    fixed.render[0] = FALSE;
    fixed.stages[0][0] = fixed.stages[0][4] = D3DTOP_SELECTARG1;
    fixed.stages[0][2] = fixed.stages[0][6] = D3DTA_DIFFUSE;
  }
};
void printTimes(const std::array<double,3>& values) {
  std::cout << '[' << values[0] << ',' << values[1] << ',' << values[2] << ']';
}
}

int deviceTest(int argc,wchar_t** argv) {
  try {
    if (argc != 3) throw std::runtime_error("--rt-device-test none|MISSING");
    std::wstring wide(argv[2]);
    std::string missing(wide.begin(),wide.end());
    _wputenv_s(L"WARVK_D3D9_STREAM",L"1");
    D3D9Backend b;
    b.initialize(64,64,nullptr,0,0,nullptr,false,nullptr,host::surface::Mode::Peer,nullptr,false,0,missing);
    StockTriangle stock(b);
    b.clear(0xff090705,1);
    b.drawFixed(stock.draw,stock.fixed);
    auto original=b.readback(0,64);
    expect(original.size()==64*64*4,"stock readback size");
    uint32_t center=0, corner=0;
    std::memcpy(&center,&original[4*(32*64+32)],4);
    std::memcpy(&corner,original.data(),4);
    expect(center==0xff18c04a && corner==0xff090705,"stock control triangle/clear pixels differ");
    b.clear(0xff090705,1);
    auto* d=b.rayDevice();
    dxvk::Rc<core::QueryTicket> ticket;
    std::shared_ptr<core::Accounting> ledger;
    if (d) {
      expect(missing=="none","forced capability miss enabled queries");
      core::Scene s;
      s.vertices={{0,0,0,0,0,0,{}},{1,0,0,0,1,0,{}},{0,1,0,0,0,1,{}}};
      core::Instance inst{};
      inst.objectToWorld[0]=inst.objectToWorld[5]=inst.objectToWorld[10]=1;
      inst.material={0,0.5f,0};
      s.instances.push_back(inst);
      inst.objectToWorld[3]=2;
      inst.material={0xffff00ff,0.5f,1};
      s.instances.push_back(inst);
      const auto ray=[](float x,float y){return core::Ray{{x,y,2,0.01f},{0,0,-1,8}};};
      if (d->measure) ledger=core::makeAccounting();
      DxvkRecording recording(b.beginRayCommands());
      ticket=core::recordQuery(*d,recording,s,{ray(.2f,.2f),ray(2.7f,.1f),ray(6,.2f),ray(2.2f,.2f)},ledger);
      expect(!ticket->retired(),"recorded resources retired before submission");
      bool earlyRejected=false;
      try { ticket->read(); } catch (const std::logic_error&) { earlyRejected=true; }
      expect(earlyRejected,"premature readback accepted");
    }
    // The very next draw uses the unchanged DXVK stock pipeline and bindings.
    b.drawFixed(stock.draw,stock.fixed);
    if (ticket) expect(b.testPendingRaySubmission(*ticket),"query did not survive a blocked GPU submission");
    auto after=b.readback(0,64);
    expect(original==after,"stock draw after query differs");
    std::cout << "{\"enabled\":" << (d?"true":"false") << ",\"descriptor_buffer\":" << (b.usesDescriptorBuffer()?"true":"false")
              << ",\"stock_equal_bytes\":" << after.size();
    if (ticket) {
      expect(ticket->retired(),"GPU completed but query owner still in flight");
      const auto sample=ticket->read();
      const int expected[]={0,-1,-1,1};
      const unsigned candidates[]={0,1,0,1};
      expect(sample.hits.size()==4,"ray result count");
      std::cout << ",\"hits\":[";
      for (unsigned i=0;i<4;++i) {
        const auto& hit=sample.hits[i];
        if (i) std::cout << ',';
        std::cout << '[' << hit.instance << ',' << hit.primitive << ',' << hit.candidates << ',' << hit.distance << ']';
        expect(hit.instance==expected[i] && hit.candidates==candidates[i] &&
               hit.primitive==(expected[i]<0?-1:0) && std::abs(hit.distance-(expected[i]<0?-1.f:2.f))<0.0001f,
               "ray hit, alpha candidate or distance differs");
      }
      std::cout << "],\"retained_while_gpu_blocked\":true,\"retired\":true";
      if (sample.measured) {
        std::cout << ",\"cpu_ms\":"; printTimes(sample.cpuMs);
        std::cout << ",\"gpu_ms\":";
        if (sample.gpuAvailable) printTimes(sample.gpuMs); else std::cout << "null";
      }
      ticket=nullptr;
      if (ledger) {
        expect(!ledger->liveHandles(),"query handles still live after retirement");
        expect(ledger->peakDeviceBytes() && !ledger->liveDeviceBytes(),"query allocation lifetime unbalanced");
        std::cout << ",\"peak_device_bytes\":" << ledger->peakDeviceBytes()
                  << ",\"live_device_bytes\":" << ledger->liveDeviceBytes()
                  << ",\"resources\":" << ledger->json();
      }
    }
    b.destroy(D3D9Backend::ResourceType::Declaration,1);
    b.destroy(D3D9Backend::ResourceType::VertexBuffer,1);
    b.finish();
    std::cout << "}\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "device test: " << e.what() << '\n';
    return 1;
  }
}
}
