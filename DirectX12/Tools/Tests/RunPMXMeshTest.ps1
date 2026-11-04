$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\90_Legacy\PMX\PMXMesh.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('PMXMesh::PMXMesh(')
if ($begin -lt 0) { throw 'PMXMesh implementation not found' }
$prefix = @'
#include <memory>
#include <string>
int live = 0, updates = 0, draws = 0, plays = 0, matrix = 0;
float beginFrame = 0, endFrame = 0, speed = 0, frame = 0;
std::string motion;
struct MmdlRenderer {};
struct Transform { int GetMatrix() const { return 42; } };
struct PMXActor {
    PMXActor(const char*, MmdlRenderer&) { ++live; }
    ~PMXActor() { --live; }
    void Update() { ++updates; } void Draw() { ++draws; }
    void SetWorldMatrix(int value) { matrix = value; }
    void LoadVMDFile(const std::string& path) { motion = path; }
    void PlayAnimation() { ++plays; }
    void SetCurrentFrame(float value) { frame = value; }
    float GetCurrentAnimationTime() const { return 60.0f; }
    void SetPlaybackRange(float first, float last) { beginFrame = first; endFrame = last; }
    void SetAnimationSpeed(float value) { speed = value; }
    float GetLocalHeight() const { return 2.0f; }
};
struct AnimationClipData { float StartFrame, EndFrame, Speed; };
struct AnimationClipTable {
    static constexpr const char* DEFAULT_FILE_PATH = "clips.json";
    AnimationClipData clip{2, 20, 1.5f};
    void Load(const char*) {}
    const AnimationClipData* Find(const char* name) const { return std::string(name) == "run" ? &clip : nullptr; }
};
class PMXMesh {
public:
    PMXMesh(const std::string&, MmdlRenderer&); ~PMXMesh();
    void Update(); void Draw(); void SetWorldTransform(const Transform&); void PlayNamedClip(const std::string&);
    void SetCurrentFrame(float); float GetCurrentAnimationSeconds() const; void LoadMotion(const std::string&);
    void Play(); void ApplyAnimationClip(float,float,float);
#if _DEBUG
    float GetLocalHeight() const;
#endif
private:
    std::unique_ptr<PMXActor> m_pActor;
};
'@
$test = @'
int main() {
    MmdlRenderer renderer;
    {
        PMXMesh mesh("model.pmx", renderer);
        if (live != 1) return 1;
        mesh.Update(); mesh.Draw(); mesh.SetWorldTransform({}); mesh.LoadMotion("move.vmd");
        mesh.SetCurrentFrame(10); mesh.PlayNamedClip("run");
        if (updates != 1 || draws != 1 || matrix != 42 || plays != 1 || motion != "move.vmd" || frame != 10 ||
            beginFrame != 2 || endFrame != 20 || speed != 1.5f || mesh.GetCurrentAnimationSeconds() != 2) return 2;
        mesh.PlayNamedClip("missing");
        if (beginFrame != 2 || endFrame != 20 || speed != 1.5f) return 3;
        mesh.Play(); if (plays != 2) return 4;
#if _DEBUG
        if (mesh.GetLocalHeight() != 2) return 5;
#endif
    }
    return live == 0 ? 0 : 6;
}
'@
$temp = Join-Path $env:TEMP ('senzan-pmxmesh-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config PMX mesh test passed"
}
