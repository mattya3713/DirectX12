$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$path = Join-Path $project 'SourceCode\00_Game\80_CutScene\CutScenePlayer.cpp'
$source = [IO.File]::ReadAllText($path, [Text.Encoding]::UTF8)
$begin = $source.IndexOf('bool CutScenePlayer::PlayEvent(')
$end = $source.IndexOf('// 再生を中断.', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'PlayEvent not found' }
$prefix = @'
#include <vector>
#include <string>
#include <functional>
#include <cmath>
#include <limits>
#include <cstdlib>
#include <new>
#include <utility>
#include <type_traits>
int fail_after=-1;
void* operator new(std::size_t n){ if(fail_after>=0 && fail_after--==0) throw std::bad_alloc{}; if(void* p=std::malloc(n?n:1)) return p; throw std::bad_alloc{}; }
void operator delete(void* p) noexcept{std::free(p);} void operator delete(void* p,std::size_t) noexcept{std::free(p);}
struct CutSceneTrack { int marker; bool SortKeyframes(){return true;} };
struct CutSceneEvent { std::vector<CutSceneTrack> Tracks; std::string Name; float TotalDuration; };
class CutScenePlayer { public: std::vector<CutSceneTrack> m_Tracks; std::vector<bool> m_TrackStarted; std::string m_EventName; float m_TotalDuration{},m_ElapsedTime{},m_CameraFovDegrees{}; bool m_IsPlaying{}; std::function<void()> m_OnFinished; bool m_TargetResolveWarned{}; bool PlayEvent(const CutSceneEvent&,std::function<void()>,float); };

'@
$suffix = @'

int main(){
 static_assert(std::is_nothrow_move_assignable_v<std::vector<CutSceneTrack>> && std::is_nothrow_move_assignable_v<std::vector<bool>> && std::is_nothrow_move_assignable_v<std::string> && std::is_nothrow_move_assignable_v<std::function<void()>>);
 CutSceneEvent event{}; event.Tracks.resize(128,{2});event.Name=std::string(300,'n');event.TotalDuration=8;
 int failures=0; for(int step=0;step<3;++step){CutScenePlayer p{};p.m_Tracks.push_back({1});p.m_TrackStarted.push_back(true);p.m_EventName="old";p.m_TotalDuration=3;p.m_IsPlaying=true; bool caught=false;fail_after=step;try{p.PlayEvent(event,{},35);}catch(const std::bad_alloc&){caught=true;}fail_after=-1;if(!caught)continue;++failures;if(p.m_Tracks.size()!=1||p.m_Tracks[0].marker!=1||p.m_TrackStarted.size()!=1||!p.m_TrackStarted[0]||p.m_EventName!="old"||p.m_TotalDuration!=3||!p.m_IsPlaying)return 10+step; }
 if(failures!=3)return 19; CutScenePlayer p{}; if(!p.PlayEvent(event,{},35)||p.m_Tracks.size()!=128||p.m_EventName!=event.Name||p.m_TotalDuration!=8||!p.m_IsPlaying)return 20;
 for(float invalid : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()}) {
  event.TotalDuration=invalid;event.Name="invalid";
  if(p.PlayEvent(event,{},35))return 21;
  if(p.m_TotalDuration!=8||p.m_EventName=="invalid"||!p.m_IsPlaying)return 22;
 }
 return 0;}

'@
$temp = Join-Path $env:TEMP ('senzan-cutscene-prepare-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), $prefix + $source.Substring($begin, $end - $begin) + $suffix, [Text.UTF8Encoding]::new($true))
$vcvars = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $batch = Join-Path $temp ($config + '.cmd')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc /W4 $flags test.cpp /Fe:test.exe`r`n@if errorlevel 1 exit /b %errorlevel%`r`n@test.exe`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config cutscene preparation test passed"
}
