$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\20_Render\Sprite\SpriteRenderer.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('UINT& count = Is3D ? m_Count3D[frame]')
$end = $source.IndexOf('if (count >=', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'Sprite counter logic not found' }
$frameBegin = $source.IndexOf('void SpriteRenderer::BeginFrame()')
$frameEnd = $source.IndexOf('void SpriteRenderer::DrawQuad(', $frameBegin)
if ($frameBegin -lt 0 -or $frameEnd -le $frameBegin) { throw 'Sprite frame reset not found' }
$collectBegin = $source.IndexOf('void SpriteRenderer::CollectRetiredSrvHeaps()')
if ($collectBegin -lt 0 -or $collectBegin -ge $frameBegin) { throw 'Sprite heap collection not found' }
$frameMethod = $source.Substring($collectBegin, $frameEnd - $collectBegin).Replace('SpriteRenderer::', 'Counters::')
$prefix = @'
#include <climits>
#include <memory>
#include <vector>

using UINT = unsigned int;
using UINT64 = unsigned long long;

struct Device {
    UINT frame{};
    UINT64 submitted[2]{};
    UINT64 completed{};
    UINT GetFrameIndex() const { return frame; }
    UINT64 GetUploadRequiredFence(UINT Slot) const { return submitted[Slot]; }
    UINT64 GetUploadCompletedFence() const { return completed; }
};

struct Counters {
    struct RetiredSrvHeap {
        std::shared_ptr<int> Heap;
        UINT FrameSlot;
        UINT64 PreviousFence;
    };
    Device m_Dx12{};
    std::vector<RetiredSrvHeap> m_RetiredSrvHeaps;
    void CollectRetiredSrvHeaps();
    UINT m_Count2D[2]{};
    UINT m_LastFrame2D{ UINT_MAX };
    UINT m_Count3D[2]{};
    UINT m_LastFrame3D{ UINT_MAX };
    void BeginFrame();
    UINT Draw(bool Is3D, UINT frame) {
'@
$suffix = @'
        return count++;
    }
};
int main() {
    Counters first{}, second{};
    if (first.Draw(false, 0) != 0 || first.Draw(false, 0) != 1) return 1;
    if (second.Draw(false, 0) != 0 || first.Draw(false, 0) != 2) return 2;
    if (first.Draw(true, 0) != 0 || first.Draw(false, 1) != 0) return 3;
    if (first.Draw(false, 0) != 0 || second.Draw(false, 0) != 1) return 4;
    first.m_Dx12.frame = 0;
    first.BeginFrame();
    if (first.Draw(false, 0) != 0 || first.Draw(true, 0) != 0) return 5;
    if (second.Draw(false, 0) != 2) return 6;

    // A recorded frame can still reference the old heap before its submission.
    auto old_heap = std::make_shared<int>(1);
    const std::weak_ptr<int> old_reference = old_heap;
    first.m_RetiredSrvHeaps.push_back({ std::move(old_heap), 0, 4 });
    first.m_Dx12.submitted[0] = 4;
    first.m_Dx12.submitted[1] = 5;
    first.m_Dx12.completed = 5;
    first.BeginFrame();
    if (old_reference.expired()) return 7;

    // Submission alone is not GPU completion.
    first.m_Dx12.submitted[0] = 6;
    first.m_Dx12.frame = 1;
    first.BeginFrame();
    if (old_reference.expired()) return 8;

    first.m_Dx12.completed = 6;
    first.BeginFrame();
    if (!old_reference.expired() || !first.m_RetiredSrvHeaps.empty()) return 9;
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-sprite-counter-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
$suffix = $suffix.Replace('int main() {', ($frameMethod + "`r`nint main() {"))
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $suffix), [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config sprite counter test passed"
}
