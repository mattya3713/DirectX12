$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\20_Render\Debug\DebugGrid.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('void DebugGrid::Draw()')
$end = $source.IndexOf('// 描画用パイプラインを作る.', $begin)
$slotSize = [regex]::Match($source, 'constexpr UINT CONSTANT_SLOT_SIZE\s*=\s*[^;]+;')
$passCount = [regex]::Match($source, 'constexpr UINT DRAW_PASS_COUNT\s*=\s*[^;]+;')
if ($begin -lt 0 -or $end -le $begin -or !$slotSize.Success -or !$passCount.Success) { throw 'DebugGrid frame definitions not found' }

$prefix = @'
#include <cstddef>
#include <cstdint>
using UINT = unsigned;
constexpr UINT D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT = 256;
constexpr int D3D_PRIMITIVE_TOPOLOGY_LINELIST = 2;
namespace DirectX {
struct alignas(16) XMMATRIX { int Value = 0; int Padding[3]{}; };
XMMATRIX XMMatrixTranslation(float, float, float z) { return {static_cast<int>(z)}; }
XMMATRIX operator*(XMMATRIX a, XMMATRIX b) { return {a.Value + b.Value}; }
}
struct CameraBase { DirectX::XMMATRIX GetViewProjMatrix() { return {7}; } };
struct CameraManager { CameraBase Camera; CameraBase* GetActive() { return &Camera; } };
struct ServiceLocator { template<class T> static T* Get() { static T object; return &object; } };
struct ID3D12GraphicsCommandList {
    std::uint64_t Address = 0;
    void SetGraphicsRootSignature(void*) {} void SetPipelineState(void*) {}
    void IASetVertexBuffers(int, int, void*) {} void IASetPrimitiveTopology(int) {}
    void SetGraphicsRootConstantBufferView(int, std::uint64_t address) { Address = address; }
    void DrawInstanced(UINT, int, int, int) {}
};
struct Resource { std::uint64_t GetGPUVirtualAddress() { return 4096; } };
template<class T> struct Ptr { T* Value{}; T* Get() { return Value; } T* operator->() { return Value; } };
struct Device {
    UINT Frame{}; bool EditorPass{}; ID3D12GraphicsCommandList CommandList{};
    UINT GetFrameIndex() { return Frame; } bool IsDrawingEditorPass() { return EditorPass; }
    Ptr<ID3D12GraphicsCommandList> GetCommandList() { return {&CommandList}; }
};
struct DebugGrid {
    Device& m_Dx12; DirectX::XMMATRIX* m_pMappedConstantBuffer; float m_OffsetZ{};
    Ptr<int> m_pRootSignature{}, m_pPipelineState{}; int m_VertexBufferView{};
    Ptr<Resource> m_pConstantBuffer; UINT m_VertexCount{};
    void Draw();
};
'@
$test = @'
int main() {
    if (CONSTANT_SLOT_SIZE != 256 || DRAW_PASS_COUNT != 2) return 1;
    alignas(256) std::byte buffer[1024]{};
    Device device{}; Resource resource{};
    DebugGrid grid{device, reinterpret_cast<DirectX::XMMATRIX*>(buffer), 0, {}, {}, 0, {&resource}, 0};
    for (UINT frame = 0; frame < 2; ++frame) {
        for (UINT pass = 0; pass < 2; ++pass) {
            device.Frame = frame; device.EditorPass = pass != 0;
            grid.m_OffsetZ = static_cast<float>(10 * frame + pass);
            grid.Draw();
            const UINT offset = (frame * 2 + pass) * 256;
            if (device.CommandList.Address != 4096 + offset) return 2;
        }
    }
    for (UINT frame = 0; frame < 2; ++frame) {
        for (UINT pass = 0; pass < 2; ++pass) {
            const auto* matrix = reinterpret_cast<const DirectX::XMMATRIX*>(buffer + (frame * 2 + pass) * 256);
            if (matrix->Value != static_cast<int>(10 * frame + pass) + 7) return 3;
        }
    }
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-grid-slots-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
$code = $prefix + "`n" + $slotSize.Value + "`n" + $passCount.Value + "`n" + $source.Substring($begin, $end - $begin) + "`n" + $test
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), $code, [Text.UTF8Encoding]::new($true))
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od' } else { '/MD /O2' }
    $exe = Join-Path $temp ($config + '.exe')
    $batch = Join-Path $temp ($config + '.cmd')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc /W4 $flags /Fe`"$exe`" test.cpp`r`n@if errorlevel 1 exit /b 1`r`n@`"$exe`"`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config grid frame slots passed"
}
