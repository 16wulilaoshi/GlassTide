// Standalone offline regression probe. Pass the absolute path of the glass shader.
// Uses the project's live GlassParams and HLSL; never opens an HWND or reads desktop content.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "render/glass_renderer.h"
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <wincodec.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <vector>
using atrium::GlassParams;
using winrt::com_ptr;
static const wchar_t* shader;
#define OK(expr) do { HRESULT hr__ = (expr); if (FAILED(hr__)) { std::printf("ERROR line %d, hr=%08lx: %s\n", __LINE__, (unsigned long)hr__, #expr); throw 1; } } while(0)

struct Pixel { float r,g,b,a; };
struct Bgra { BYTE b,g,r,a; };
constexpr int halfSize = 148, side = 2*halfSize + 1;
static std::vector<Bgra> proof(side*3*side*2), mask(proof.size());
BYTE unorm(float x) { return static_cast<BYTE>(std::lround(std::clamp(x,0.f,1.f)*255.f)); }
void savePng(const wchar_t* path, std::vector<Bgra>& data) {
    com_ptr<IWICImagingFactory> f; com_ptr<IWICStream> s; com_ptr<IWICBitmapEncoder> e; com_ptr<IWICBitmapFrameEncode> frame;
    OK(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(f.put())));
    OK(f->CreateStream(s.put())); OK(s->InitializeFromFilename(path, GENERIC_WRITE));
    OK(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, e.put()));
    OK(e->Initialize(s.get(),WICBitmapEncoderNoCache)); OK(e->CreateNewFrame(frame.put(),nullptr));
    OK(frame->Initialize(nullptr)); OK(frame->SetSize(side*3,side*2));
    auto fmt=GUID_WICPixelFormat32bppBGRA; OK(frame->SetPixelFormat(&fmt));
    if (fmt != GUID_WICPixelFormat32bppBGRA) throw 2;
    OK(frame->WritePixels(side*2,side*3*4,UINT(data.size()*4),reinterpret_cast<BYTE*>(data.data())));
    OK(frame->Commit()); OK(e->Commit());
}
com_ptr<ID3DBlob> compile(const char* entry,const char* profile) {
    com_ptr<ID3DBlob> blob,diag;
    auto hr=D3DCompileFromFile(shader,nullptr,D3D_COMPILE_STANDARD_FILE_INCLUDE,entry,profile,
              D3DCOMPILE_OPTIMIZATION_LEVEL3|D3DCOMPILE_WARNINGS_ARE_ERRORS,0,blob.put(),diag.put());
    if(diag) std::fwrite(diag->GetBufferPointer(),1,diag->GetBufferSize(),stdout);
    OK(hr); return blob;
}
struct Probe {
    com_ptr<ID3D11Device> dev; com_ptr<ID3D11DeviceContext> ctx;
    com_ptr<ID3D11VertexShader> vs; com_ptr<ID3D11PixelShader> ps;
    com_ptr<ID3D11Buffer> cb; com_ptr<ID3D11SamplerState> sampler;
    com_ptr<ID3D11Texture2D> render,staging,input;
    com_ptr<ID3D11RenderTargetView> target; com_ptr<ID3D11ShaderResourceView> bg;
    std::vector<Bgra> backdrop;
    int n=0,mid=0; float scale=1;
    void init(){
        const D3D_FEATURE_LEVEL fl=D3D_FEATURE_LEVEL_11_0;
        OK(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,&fl,1,
             D3D11_SDK_VERSION,dev.put(),nullptr,ctx.put()));
        auto v=compile("VS","vs_5_0"), p=compile("PS","ps_5_0");
        OK(dev->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,vs.put()));
        OK(dev->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,ps.put()));
        com_ptr<ID3D11ShaderReflection> reflect;
        OK(D3DReflect(p->GetBufferPointer(),p->GetBufferSize(),IID_PPV_ARGS(reflect.put())));
        auto params=reflect->GetConstantBufferByName("GlassParams");
        D3D11_SHADER_BUFFER_DESC buf{}; OK(params->GetDesc(&buf));
        D3D11_SHADER_VARIABLE_DESC neck{}; OK(params->GetVariableByName("Neck")->GetDesc(&neck));
        std::printf("D3D11 WARP / SM5 / O3 WX; GlassParams C++=%zu GPU=%u Neck C++=%zu GPU=%u\n",
           sizeof(GlassParams),buf.Size,offsetof(GlassParams,neckX),neck.StartOffset);
        if (buf.Size!=sizeof(GlassParams)||neck.StartOffset!=offsetof(GlassParams,neckX)||neck.Size!=16) throw 3;
        D3D11_BUFFER_DESC bd{sizeof(GlassParams),D3D11_USAGE_DEFAULT,D3D11_BIND_CONSTANT_BUFFER};
        OK(dev->CreateBuffer(&bd,nullptr,cb.put()));
        D3D11_SAMPLER_DESC sd{}; sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP; sd.MaxLOD=D3D11_FLOAT32_MAX;
        sd.ComparisonFunc=D3D11_COMPARISON_NEVER; sd.MaxAnisotropy=1;
        OK(dev->CreateSamplerState(&sd,sampler.put()));
        auto s=sampler.get();auto c=cb.get();
        ctx->PSSetSamplers(0,1,&s);ctx->PSSetConstantBuffers(0,1,&c);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs.get(),nullptr,0);ctx->PSSetShader(ps.get(),nullptr,0);
    }
    void setup(float z){
        render=nullptr;staging=nullptr;input=nullptr;target=nullptr;bg=nullptr;
        scale=z; mid=int(std::lround(halfSize*z));n=mid*2+1;
        D3D11_TEXTURE2D_DESC d{}; d.Width=d.Height=UINT(n); d.ArraySize=d.MipLevels=d.SampleDesc.Count=1;
        d.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;d.BindFlags=D3D11_BIND_RENDER_TARGET;
        OK(dev->CreateTexture2D(&d,nullptr,render.put())); OK(dev->CreateRenderTargetView(render.get(),nullptr,target.put()));
        d.Usage=D3D11_USAGE_STAGING; d.BindFlags=0; d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        OK(dev->CreateTexture2D(&d,nullptr,staging.put()));
        d.Format=DXGI_FORMAT_B8G8R8A8_UNORM; d.MipLevels=0; d.Usage=D3D11_USAGE_DEFAULT;d.CPUAccessFlags=0;
        d.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;d.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        OK(dev->CreateTexture2D(&d,nullptr,input.put()));
        backdrop.resize(n*n);
        for(int y=0;y<n;++y) for(int x=0;x<n;++x) {
            float u=float(x)/n,v=float(y)/n;
            float slant=.5f+.5f*std::cos((u-.48f*v)*16.f);
            float grid=(x % int(23*z)==0 || y % int(23*z)==0) ? .11f : 0;
            backdrop[y*n+x]={unorm(.68f-.30f*u+.11f*slant+grid),unorm(.18f+.32f*v+.12f*slant+grid),
                unorm(.12f+.56f*u+.08f*slant+grid),255};
        }
        ctx->UpdateSubresource(input.get(),0,nullptr,backdrop.data(),n*4,0);
        OK(dev->CreateShaderResourceView(input.get(),nullptr,bg.put()));
        ctx->GenerateMips(bg.get());
        auto view=bg.get();ctx->PSSetShaderResources(0,1,&view);
        D3D11_VIEWPORT vp{0,0,float(n),float(n),0,1};ctx->RSSetViewports(1,&vp);
    }
    bool test(bool flat,bool vertical,int mode){
        // mode: 0 = separate reference, 1 = local contact, 2 = far apart.
        const float gap=mode==2?40.f:10.f, length=flat?252.5f:77.5f, z=scale, c=mid+.5f;
        GlassParams p{};
        p.sizeX=p.sizeY=p.roiSizeX=p.roiSizeY=float(n);
        p.radius=(flat?32.f:38.75f)*z; p.edge=16*z; p.refract=13*z; p.dispersion=.03f;
        p.blurMix=.95f;p.blurLod=2.4f+std::log2(z);p.tintMix=.065f;p.tintR=p.tintG=p.tintB=p.tintA=1;
        p.highlight=.65f;p.shadow=0;p.inset=14*z;p.lightX=-.6f;p.lightY=-.8f;
        p.deckScale=z;p.partCount=2;p.partMix=0;p.melt=mode==0?0.f:46.f*z;
        p.neckX=p.neckY=c;p.neckRadius=60*z;p.neckBlend=1;
        for(int i=0;i<2;++i){
            const float left=c+(i==0?-gap*.5f-77.5f:gap*.5f)*z;
            float* q=p.parts[i];
            q[0]=left;q[1]=c-length*.5f*z;q[2]=left+77.5f*z;q[3]=c+length*.5f*z;
            if(vertical){std::swap(q[0],q[1]);std::swap(q[2],q[3]);}
            for(float& r:p.partRadii[i])r=p.radius;
        }
        p.shapeL=p.parts[0][0];p.shapeT=p.parts[0][1];p.shapeR=p.parts[1][2];p.shapeB=p.parts[1][3];
        auto rt=target.get();const float clear[4]={};
        ctx->ClearRenderTargetView(rt,clear);ctx->OMSetRenderTargets(1,&rt,nullptr);
        ctx->UpdateSubresource(cb.get(),0,nullptr,&p,0,0);ctx->Draw(3,0);
        ctx->OMSetRenderTargets(0,nullptr,nullptr); ctx->CopyResource(staging.get(),render.get());
        D3D11_MAPPED_SUBRESOURCE m{}; OK(ctx->Map(staging.get(),0,D3D11_MAP_READ,0,&m));
        auto px=[&](int x,int y)->Pixel{return reinterpret_cast<const Pixel*>(static_cast<const BYTE*>(m.pData)+size_t(y)*m.RowPitch)[x];};
        auto local=[&](int x,int y)->Pixel{return vertical?px(mid+y,mid+x):px(mid+x,mid+y);};
        int bad=0,covered=0,runs=0;float remote=0,leak=0,inside=1;
        bool last=false;
        for(int i=-mid;i<=mid;++i) {
            const float a=local(0,i).a;
            if(a>=.5f){++covered;if(!last)++runs;}last=a>=.5f;
            if(std::abs(i)>=60*z)remote=std::max(remote,a);
            if(mode!=1)leak=std::max(leak,a);
            if(mode==1&&std::abs(i)<=12*z)inside=std::min(inside,local(i,0).a);
        }
        for(int y=0;y<n;++y) for(int x=0;x<n;++x){
            const auto q=px(x,y);
            if(!std::isfinite(q.r+q.g+q.b+q.a)||std::min({q.r,q.g,q.b,q.a})<-.0001f || q.a>1.0001f ||
                std::max({q.r,q.g,q.b})>q.a+.0001f)++bad;
            if(z==1&&!vertical){
                const auto bgp=backdrop[y*n+x];
                const auto at=(y+int(flat)*n)*(3*n)+x+mode*n;
                auto over=[&](float channel,BYTE base){return unorm(channel+(1-q.a)*(base/255.f));};
                proof[at]={over(q.b,bgp.b),over(q.g,bgp.g),over(q.r,bgp.r),255};
                const auto a=unorm(q.a); mask[at]={a,a,a,255};
            }
        }
        const auto ctr=local(0,0);
        const float body=std::min(local(int(42*z),0).a,local(-int(42*z),0).a);
        const bool ok=bad==0 && body>.999f && remote<.001f && (mode==1?
              (ctr.a>.999f && inside>.999f && runs==1 && covered>=18*z && covered<=58*z && ctr.r+ctr.g+ctr.b>.10f):
              (leak<.001f && covered==0));
        std::printf("%s z=%.2f %s %s gap=%.0f melt=%.0f center RGBA=%.3f,%.3f,%.3f,%.3f bridge=%.2f DIP remoteMaxA=%.4f bodyMinA=%.3f invalid=%d\n",
           ok?"PASS":"FAIL",z,flat?"bars":"discs",vertical?"Y":"X",gap,p.melt/z,ctr.r,ctr.g,ctr.b,ctr.a,covered/z,remote,body,bad);
        ctx->Unmap(staging.get(),0);
        return ok;
    }
};
int wmain(int argc, wchar_t** argv){
    if (argc != 2) return 2;
    shader = argv[1];
    try{
        OK(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
        Probe gpu;gpu.init();
        int total=0,failed=0;
        for(float z:{1.f,1.25f,2.f}) {
            gpu.setup(z);
            for(bool flat:{false,true}) for(bool vertical:{false,true}) for(int mode:{0,1,2}){
                ++total;if(!gpu.test(flat,vertical,mode))++failed;
            }
        }
        savePng(L"synthetic.png",proof); savePng(L"coverage.png",mask);
        std::printf("cases=%d failures=%d\n",total,failed);
        CoUninitialize();
        return failed?1:0;
    }catch(int n){return n+1;}
}
