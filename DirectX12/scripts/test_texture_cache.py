"""Exercise the actual texture loader/cache methods on WARP, without a window."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
DEVICE = Path('DirectX12/SourceCode/10_Ggraphic/10_Device/DirectX')


def definition(text, signature):
    start = text.index(signature)
    masked = re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', lambda m: ' ' * len(m[0]), text, flags=re.S)
    first = masked.index('{', start)
    depth = 1
    for index in range(first + 1, len(masked)):
        depth += (masked[index] == '{') - (masked[index] == '}')
        if not depth:
            return text[start:index + 1]
    raise ValueError(signature)


PREAMBLE = r'''
#define NOMINMAX
#include <windows.h>
#include <tchar.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <DirectXTex.h>
#include <d3dx12.h>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <fstream>
#include <stdexcept>
#include "99_Utility/ComPtr/ComPtr.h"
#include "10_Ggraphic/30_Asset/Texture/CpuTextureData.h"
#include "99_Utility/String/FilePath/FilePath.h"
void Require(HRESULT hr) { if(FAILED(hr)) throw std::runtime_error("HRESULT="+std::to_string(hr)); }
void Check(bool value,const char* message) { if(!value) throw std::runtime_error(message); }
namespace MyString { STRING_CONVERSION }
class MyAssert {
public:
 template<class Method,class Object,class... Args>
 static void IsFailed(const wchar_t*,Method method,Object* object,Args&&... args) {
  Require((object->*method)(std::forward<Args>(args)...));
 }
 static std::string_view HResultToJapanese(HRESULT) { return "expected load failure"; }
};
void WaitFenceOrTerminateOnDeviceLoss(ID3D12Fence* fence,HANDLE event,UINT64 value) {
 Require(fence->SetEventOnCompletion(value,event));
 Check(WaitForSingleObject(event,10000)==WAIT_OBJECT_0,"fence timeout");
 Check(fence->GetCompletedValue()!=UINT64_MAX,"device lost");
}
class DirectX12 final {
public:
 STATS
 MyComPtr<ID3D12Device> m_pDevice12;
 MyComPtr<ID3D12CommandQueue> m_pCmdQueue;
 std::map<std::string,std::function<HRESULT(const std::wstring&,DirectX::TexMetadata*,DirectX::ScratchImage&)>> m_LoadLambdaTable;
 RESOURCE_TABLE
 MyComPtr<ID3D12Resource> GetTextureByPath(const char*,const CpuTextureData* Prepared=nullptr);
 MyComPtr<ID3D12Resource> CreateTextureFromFile(const char*,const CpuTextureData*);
 void CreateTextureLoadTable();
 EXTRA_DECLARATIONS
 void Wait() {
  MyComPtr<ID3D12Fence> fence;Require(m_pDevice12->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(fence.ReleaseAndGetAddressOf())));
  HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);Check(event!=nullptr,"event");
  Require(m_pCmdQueue->Signal(fence.Get(),1));WaitFenceOrTerminateOnDeviceLoss(fence.Get(),event,1);CloseHandle(event);
 }
};
METHODS
std::vector<unsigned char> ReadPixels(DirectX12& dx,ID3D12Resource* texture) {
 const auto desc=texture->GetDesc();D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT rows=0;UINT64 row_bytes=0,total=0;
 dx.m_pDevice12->GetCopyableFootprints(&desc,0,1,0,&fp,&rows,&row_bytes,&total);
 const auto heap=CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_READBACK);const auto buffer=CD3DX12_RESOURCE_DESC::Buffer(total);
 MyComPtr<ID3D12Resource> readback;Require(dx.m_pDevice12->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buffer,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(readback.ReleaseAndGetAddressOf())));
 MyComPtr<ID3D12CommandAllocator> alloc;MyComPtr<ID3D12GraphicsCommandList> list;
 Require(dx.m_pDevice12->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(alloc.ReleaseAndGetAddressOf())));
 Require(dx.m_pDevice12->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc.Get(),nullptr,IID_PPV_ARGS(list.ReleaseAndGetAddressOf())));
 auto barrier=CD3DX12_RESOURCE_BARRIER::Transition(texture,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE);list->ResourceBarrier(1,&barrier);
 const auto src=CD3DX12_TEXTURE_COPY_LOCATION(texture,0);const auto dst=CD3DX12_TEXTURE_COPY_LOCATION(readback.Get(),fp);list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
 barrier=CD3DX12_RESOURCE_BARRIER::Transition(texture,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);list->ResourceBarrier(1,&barrier);Require(list->Close());
 ID3D12CommandList* lists[]={list.Get()};dx.m_pCmdQueue->ExecuteCommandLists(1,lists);dx.Wait();
 void* ptr=nullptr;Require(readback->Map(0,nullptr,&ptr));std::vector<unsigned char> result;
 for(UINT y=0;y<rows;++y){auto* row=static_cast<unsigned char*>(ptr)+fp.Offset+static_cast<size_t>(y)*fp.Footprint.RowPitch;result.insert(result.end(),row,row+row_bytes);}
 readback->Unmap(0,nullptr);return result;
}
SCENE_ORDER_TEST
int main(int argc,char** argv) {
 try {
  SceneOrderTest::Run();
  Check(argc==2,"fixture root required");Require(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
  MyComPtr<ID3D12Debug> debug;Require(D3D12GetDebugInterface(IID_PPV_ARGS(debug.ReleaseAndGetAddressOf())));debug->EnableDebugLayer();
  MyComPtr<IDXGIFactory4> factory;Require(CreateDXGIFactory1(IID_PPV_ARGS(factory.ReleaseAndGetAddressOf())));MyComPtr<IDXGIAdapter> adapter;Require(factory->EnumWarpAdapter(IID_PPV_ARGS(adapter.ReleaseAndGetAddressOf())));
  DirectX12 dx;Require(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(dx.m_pDevice12.ReleaseAndGetAddressOf())));
  MyComPtr<ID3D12InfoQueue> info;Require(dx.m_pDevice12->QueryInterface(IID_PPV_ARGS(info.ReleaseAndGetAddressOf())));
  D3D12_COMMAND_QUEUE_DESC queue{};Require(dx.m_pDevice12->CreateCommandQueue(&queue,IID_PPV_ARGS(dx.m_pCmdQueue.ReleaseAndGetAddressOf())));dx.CreateTextureLoadTable();
  std::filesystem::current_path(argv[1]);
  const auto absolute=std::filesystem::absolute("images/check.png").string();
  const std::vector<std::string> aliases={"images/check.png","images\\check.png","./images/check.png","images/../images/check.png",absolute};
  std::vector<MyComPtr<ID3D12Resource>> textures;
  DirectX::ScratchImage decoded;DirectX::TexMetadata metadata{};Require(DirectX::LoadFromWICFile(L"images/check.png",DirectX::WIC_FLAGS_NONE,&metadata,decoded));
  const auto* image=decoded.GetImage(0,0,0);std::vector<unsigned char> expected(image->pixels,image->pixels+image->slicePitch);
  for(const auto& path:aliases){auto texture=dx.GetTextureByPath(path.c_str());Check(texture!=nullptr,"texture load");Check(ReadPixels(dx,texture.Get())==expected,"GPU pixels changed");textures.push_back(texture);}
  UINT64 bytes=0;for(const auto& [key,texture]:dx.m_ResourceTable){(void)key;if(texture){const auto d=texture->GetDesc();bytes+=dx.m_pDevice12->GetResourceAllocationInfo(0,1,&d).SizeInBytes;}}
#if BASELINE
  Check(dx.m_ResourceTable.size()==5,"baseline alias count");
  std::cout<<"before unique_uploads=5 allocation_bytes="<<bytes<<"\n";
#else
  const auto stats=dx.GetTextureCacheStats();Check(stats.CachedTextures==1&&stats.Uploads==1&&stats.Hits==4,"alias dedup stats");Check(stats.CachedAllocationBytes==bytes,"allocation stats");
  for(const auto& texture:textures)Check(texture.Get()==textures.front().Get(),"aliases differ");
  for(int i=0;i<100;++i)Check(dx.GetTextureByPath(aliases.front().c_str()).Get()==textures.front().Get(),"hot hit");
  Check(dx.GetTextureCacheStats().Uploads==1,"hot reupload");
  Check(!dx.GetTextureByPath(nullptr)&&!dx.GetTextureByPath(""),"empty paths");
  Check(!dx.GetTextureByPath("images/later.png"),"missing accepted");
  std::filesystem::copy_file("images/check.png","images/later.png");Check(!dx.GetTextureByPath("images/later.png"),"negative cache changed");
  auto other=dx.GetTextureByPath("other/check.png");Check(other&&other.Get()!=textures.front().Get(),"different files conflated");Check(ReadPixels(dx,other.Get())!=expected,"different pixels lost");
  dx.Wait();dx.ClearTextureCacheAfterGpuIdle();Check(dx.GetTextureCacheStats().CachedTextures==0&&dx.GetTextureCacheStats().CachedAllocationBytes==0,"scene cache retained");
  Check(ReadPixels(dx,textures.front().Get())==expected,"external ownership lost");
  textures.clear();other.Reset();
  auto retry=dx.GetTextureByPath("images/later.png");Check(retry!=nullptr,"reload after scene clear");
  Check(ReadPixels(dx,retry.Get())==expected,"retry pixels");
  dx.Wait();dx.ClearTextureCacheAfterGpuIdle();retry.Reset();
  CpuTextureData prepared(metadata,std::move(decoded));auto predecoded=dx.GetTextureByPath("images/check.png",&prepared);Check(predecoded!=nullptr&&ReadPixels(dx,predecoded.Get())==expected,"prepared path changed");
  dx.Wait();dx.ClearTextureCacheAfterGpuIdle();predecoded.Reset();
  std::cout<<"after unique_uploads=1 allocation_bytes="<<bytes<<" scene_cache_bytes=0\n";
#endif
  dx.Wait();int errors=0;for(UINT64 i=0;i<info->GetNumStoredMessages();++i){SIZE_T n=0;Require(info->GetMessage(i,nullptr,&n));std::vector<unsigned char> storage(n);auto* msg=reinterpret_cast<D3D12_MESSAGE*>(storage.data());Require(info->GetMessage(i,msg,&n));if(msg->Severity<=D3D12_MESSAGE_SEVERITY_WARNING){++errors;std::cerr<<msg->pDescription<<'\n';}}
  Check(errors==0,"D3D warnings/errors");std::cout<<"GPU pixel comparison and debug-layer checks PASS\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
'''

SCENE_ORDER = r'''
namespace SceneOrderTest {
 std::vector<std::string> events;
 class PostProcessPipeline { public: void ClearJustDodgeCircle(){events.push_back("post");} };
 class DirectX12 { public:
  void WaitForGPU(){events.push_back("wait");}
  void ResetRewindHistory(){events.push_back("rewind");}
  void ClearTextureCacheAfterGpuIdle(){events.push_back("cache");}
 };
 class ServiceLocator { public: template<class T> static T* Get(){static T value;return &value;} };
 class Scene { public:
  ~Scene(){events.push_back("destroy");}
  void Initialize(){events.push_back("init");}
  void Create(){events.push_back("create");}
  void Update(){events.push_back("update");}
  void LateUpdate(){events.push_back("late");}
 };
 class GameplayReplayScene { public: static bool ObserveRetryBeforeUpdate(Scene*,bool loaded){events.push_back(loaded?"observe1":"observe0");return true;} };
 class SceneManager { public:
  enum class eList { MainScene, MAX };
  eList m_NextSceneID=eList::MainScene;
  std::unique_ptr<Scene> m_upScene=std::make_unique<Scene>();
  void MakeScene(eList){events.push_back("make");m_upScene=std::make_unique<Scene>();}
  void Update();
 };
 SCENE_UPDATE
 void Run(){
  SceneManager manager;events.clear();manager.Update();
  std::vector<std::string> expected={"post","wait","rewind","destroy"};
#if !BASELINE
  expected.push_back("cache");
#endif
  for(const char* item:{"make","init","create","observe1","update","late"})expected.emplace_back(item);
  Check(events==expected,"scene destruction/cache/GPU wait order");
  events.clear();manager.Update();Check(events==std::vector<std::string>{"observe0","update","late"},"per-frame cache clear/stall");
  std::cout<<"actual SceneManager::Update order and no per-frame wait PASS\n";
 }
}
'''


def generate(source, baseline):
    cpp = (source / DEVICE / 'DirectX12.cpp').read_text(encoding='utf-8-sig')
    header = (ROOT / DEVICE / 'DirectX12.h').read_text(encoding='utf-8-sig')
    string_cpp = (ROOT / 'DirectX12/SourceCode/99_Utility/String/String.cpp').read_text(encoding='utf-8-sig')
    methods = [definition(cpp, s) for s in ('MyComPtr<ID3D12Resource> DirectX12::GetTextureByPath(', 'void DirectX12::CreateTextureLoadTable(', 'MyComPtr<ID3D12Resource> DirectX12::CreateTextureFromFile(')]
    extras = ''
    if not baseline:
        methods += [definition(cpp, s) for s in ('std::wstring DirectX12::MakeTextureCacheKey(', 'void DirectX12::ClearTextureCacheAfterGpuIdle(')]
        extras = 'static std::wstring MakeTextureCacheKey(const char*); void ClearTextureCacheAfterGpuIdle() noexcept; TextureCacheStats GetTextureCacheStats() const noexcept { return m_TextureCacheStats; }'
    table = 'std::map<std::string,MyComPtr<ID3D12Resource>> m_ResourceTable;' if baseline else 'std::map<std::wstring,MyComPtr<ID3D12Resource>> m_ResourceTable; std::map<std::string,std::wstring,std::less<>> m_TexturePathAliases; TextureCacheStats m_TextureCacheStats;'
    scene = (source / 'DirectX12/SourceCode/00_Game/00_Scene/SceneManager.cpp').read_text(encoding='utf-8-sig')
    order = SCENE_ORDER.replace('SCENE_UPDATE', definition(scene, 'void SceneManager::Update('))
    return PREAMBLE.replace('STRING_CONVERSION', definition(string_cpp, 'std::wstring StringToWString(')).replace('STATS', definition(header, 'struct TextureCacheStats') + ';').replace('RESOURCE_TABLE', table).replace('EXTRA_DECLARATIONS', extras).replace('METHODS', '\n'.join(methods)).replace('SCENE_ORDER_TEST', order)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--baseline-source', type=Path)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    from PIL import Image
    vswhere = Path(os.environ['ProgramFiles(x86)']) / 'Microsoft Visual Studio/Installer/vswhere.exe'
    vs = subprocess.check_output([str(vswhere), '-latest', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath'], text=True).strip()
    lib = ROOT / 'DirectX12/Data/Library/DirectXTex/DirectXTex/Bin/Desktop_2022_Win10/x64/Release'
    variants = [('before_Od', args.baseline_source.resolve(), True, 'Od')] if args.baseline_source else []
    variants += [('after_' + opt, ROOT, False, opt) for opt in ('Od', 'O2')]
    results = []
    for name, source_root, baseline, opt in variants:
        folder = output / name
        folder.mkdir()
        (folder / 'images').mkdir()
        (folder / 'other').mkdir()
        Image.new('RGBA', (64, 64), (40, 110, 170, 255)).save(folder / 'images/check.png')
        Image.new('RGBA', (64, 64), (170, 40, 110, 255)).save(folder / 'other/check.png')
        code = folder / 'test.cpp'
        code.write_text(generate(source_root, baseline), encoding='utf-8-sig')
        includes = [ROOT / 'DirectX12/SourceCode', ROOT / 'DirectX12/SourceCode/99_Utility/Singleton', ROOT / 'DirectX12/Data/Library/DirectXTex/DirectXTex', ROOT / 'DirectX12/Data/Library/DirectXTex/Common']
        command = f'@call "{vs}/Common7/Tools/VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64\n@cl /nologo /std:c++20 /EHsc /MD /W3 /WX /{opt} /DUNICODE /D_UNICODE /DBASELINE={int(baseline)} ' + ' '.join('/I"' + str(p) + '"' for p in includes) + f' "{code}" /Fe:test.exe /link /LIBPATH:"{lib}" d3d12.lib dxgi.lib dxguid.lib windowscodecs.lib ole32.lib DirectXTex.lib\n@if errorlevel 1 exit /b %errorlevel%\n@test.exe "{folder}"\n@exit /b %errorlevel%\n'
        batch = folder / 'run.cmd'
        batch.write_text(command, encoding='ascii')
        with (folder / 'test.log').open('w', encoding='utf-8') as log:
            result = subprocess.run(['cmd.exe', '/d', '/c', str(batch)], cwd=folder, stdout=log, stderr=subprocess.STDOUT, timeout=120)
        record = dict(variant=name, exit_code=result.returncode, log=str(folder / 'test.log'))
        results.append(record)
        print(json.dumps(record), flush=True)
        if result.returncode:
            print((folder / 'test.log').read_text(encoding='utf-8')[-10000:])
            break
    (output / 'results.json').write_text(json.dumps(results, indent=2), encoding='utf-8')
    return int(any(r['exit_code'] for r in results))


if __name__ == '__main__':
    raise SystemExit(main())
