$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$header = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\30_Asset\RuntimeModel\Mstc\MstcActor.h'), [Text.Encoding]::UTF8)
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\30_Asset\RuntimeModel\Mstc\MstcActor.cpp'), [Text.Encoding]::UTF8)
$setter = [regex]::Match($header, 'void SetWorldMatrix\(const DirectX::XMMATRIX& World\) noexcept\s*\{[^}]*\}')
$draw = [regex]::Match($source, '(?ms)^void MstcActor::Draw\(\)\r?\n\{.*?^\}')
$descBegin = $source.IndexOf('D3D12_CONSTANT_BUFFER_VIEW_DESC transform_cbv_desc = {};')
$descEnd = $source.IndexOf('// --- b2(Material CBV) ---', $descBegin)
if (!$setter.Success -or !$draw.Success -or $descBegin -lt 0 -or $descEnd -le $descBegin) { throw 'Mstc frame definitions not found' }
$prefix = @'
#include <cstdint>
#include <cstddef>
#include <stdexcept>
#include <vector>
using UINT = unsigned int;
using UINT64 = std::uint64_t;
namespace DirectX { struct XMMATRIX { int Value; }; }
struct MstcTransformConstantBuffer { DirectX::XMMATRIX World; };
struct D3D12_GPU_DESCRIPTOR_HANDLE { UINT64 ptr; };
struct D3D12_CONSTANT_BUFFER_VIEW_DESC { UINT64 BufferLocation; UINT SizeInBytes; };
struct CpuHandle { UINT64 ptr; void Offset(UINT value) { ptr += value; } };
struct ID3D12Resource { UINT64 address; UINT64 GetGPUVirtualAddress() const { return address; } };
struct ID3D12DescriptorHeap { D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandleForHeapStart() const { return {1000}; } };
template<class T> struct Ptr { T* value; T* Get() const { return value; } T* operator->() const { return value; } };
struct Device {
    std::vector<UINT64> addresses, handles;
    void CreateConstantBufferView(const D3D12_CONSTANT_BUFFER_VIEW_DESC* desc, CpuHandle handle) {
        addresses.push_back(desc->BufferLocation); handles.push_back(handle.ptr);
        if (desc->SizeInBytes != 256) throw std::runtime_error("invalid CBV size");
    }
};
struct CommandList {
    UINT64 transform = 0, material = 0;
    int drawCount = 0;
    void IASetVertexBuffers(int,int,const int*) {} void IASetIndexBuffer(const int*) {}
    void IASetPrimitiveTopology(int) {} void SetDescriptorHeaps(std::size_t,ID3D12DescriptorHeap**) {}
    void SetGraphicsRootConstantBufferView(int,UINT64) {}
    void SetGraphicsRootDescriptorTable(int index,D3D12_GPU_DESCRIPTOR_HANDLE handle) {
        if (index == 1) transform = handle.ptr; else if (index == 2) material = handle.ptr;
    }
    void DrawIndexedInstanced(UINT,int,int,int,int) { ++drawCount; }
};
constexpr int D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST = 4;
constexpr UINT TRANSFORM_CB_ALIGNED_SIZE = 256;
class DirectX12 {
public:
    static constexpr UINT FrameBufferCount = 2;
    UINT frame = 0; CommandList commands{}; ID3D12Resource scene{5000};
    CommandList* GetCommandList() { return &commands; }
    ID3D12Resource* GetSceneConstantBuffer() { return &scene; }
    UINT GetFrameIndex() const { return frame; }
};
alignas(256) std::uint8_t testStorage[512]{};
class MstcActor {
public:
    DirectX12& m_Dx12; int m_VertexBufferView{}, m_IndexBufferView{};
    ID3D12DescriptorHeap heap{}; Ptr<ID3D12DescriptorHeap> m_cpCbvSrvUavHeap{&heap};
    ID3D12Resource transform{8000}; Ptr<ID3D12Resource> m_cpTransformConstantBuffer{&transform};
    UINT m_CbvSrvUavDescriptorSize = 32, m_IndexCount = 3;
    std::uint8_t* storage = testStorage;
    MstcTransformConstantBuffer* m_pMappedTransformCB = reinterpret_cast<MstcTransformConstantBuffer*>(storage);
    DirectX::XMMATRIX m_WorldMatrix{};
    explicit MstcActor(DirectX12& dx) : m_Dx12(dx) {}
'@
$suffix = @'
    void Draw();
    void CreateTestDescriptors(Device* p_device, CpuHandle& current_cpu_handle) {
'@
$afterDescriptors = @'
    }
};
'@
$test = @'
int main() {
    DirectX12 dx{}; MstcActor actor{dx}; Device device{}; CpuHandle cpu{1032};
    actor.CreateTestDescriptors(&device, cpu);
    if (device.addresses.size() != 2 || device.addresses[0] != 8000 || device.addresses[1] != 8256 ||
        device.handles[0] != 1032 || device.handles[1] != 1064 || cpu.ptr != 1096) return 1;
    actor.SetWorldMatrix({11});
    if (reinterpret_cast<MstcTransformConstantBuffer*>(actor.storage)->World.Value != 0) return 2;
    actor.Draw();
    if (reinterpret_cast<MstcTransformConstantBuffer*>(actor.storage)->World.Value != 11 ||
        dx.commands.transform != 1032 || dx.commands.material != 1096) return 3;
    dx.frame = 1; actor.SetWorldMatrix({22}); actor.Draw();
    if (reinterpret_cast<MstcTransformConstantBuffer*>(actor.storage)->World.Value != 11 ||
        reinterpret_cast<MstcTransformConstantBuffer*>(actor.storage + 256)->World.Value != 22 ||
        dx.commands.transform != 1064 || dx.commands.material != 1096) return 4;
    actor.Draw();
    if (dx.commands.drawCount != 3 ||
        reinterpret_cast<MstcTransformConstantBuffer*>(actor.storage)->World.Value != 11 ||
        reinterpret_cast<MstcTransformConstantBuffer*>(actor.storage + 256)->World.Value != 22 ||
        dx.commands.transform != 1064 || dx.commands.material != 1096) return 6;
    dx.frame = 2;
    try { actor.Draw(); return 5; } catch (const std::runtime_error&) {}
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-mstc-frames-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
$code = $prefix + "`r`n" + $setter.Value + "`r`n" + $suffix + "`r`n" + $source.Substring($descBegin, $descEnd - $descBegin) + "`r`n" + $afterDescriptors + "`r`n" + $draw.Value + "`r`n" + $test
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), $code, [Text.UTF8Encoding]::new($true))
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $exe = Join-Path $temp ($config + '.exe')
    $batch = Join-Path $temp ($config + '.cmd')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc /W4 $flags /Fe`"$exe`" test.cpp`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config frame constants test passed"
}
