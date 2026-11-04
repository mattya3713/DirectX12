$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\00_Scene\Ex_Test\MotionCompare\PlayerAnimationProbeScene.h'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('bool IsChainSpeedProbe() const noexcept')
$end = $source.IndexOf('bool IsRecoveryEarly() const noexcept', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'Contact selection functions not found' }
$prefix = @'
#include <limits>
enum class eComboProbe { None, Chain, Other };
enum class eRushContact { None, Hit, Body, HitStop, Control };
struct Probe {
    eComboProbe m_ComboProbe = eComboProbe::None;
    eRushContact m_RushContact = eRushContact::None;
    float m_ComboSpeed = 0, m_RushSpeed = 0;
    unsigned int m_ProbeHz = 0;
    bool IsChainSpeedProbe() const noexcept;
    bool IsComboContactProbe() const noexcept;
};
'@
$test = @'
int main() {
    const float speeds[] = {0.0f, 1.0f, 1.6f, 2.0f, std::numeric_limits<float>::quiet_NaN()};
    const float rush[] = {0.0f, -0.0f, 1.0f, std::numeric_limits<float>::quiet_NaN()};
    const unsigned int rates[] = {0, 30, 60};
    for (int combo = 0; combo < 3; ++combo) for (int contact = 0; contact < 5; ++contact)
    for (float speed : speeds) for (float rushSpeed : rush) for (unsigned int rate : rates) {
        Probe probe;
        probe.m_ComboProbe = static_cast<eComboProbe>(combo); probe.m_RushContact = static_cast<eRushContact>(contact);
        probe.m_ComboSpeed = speed; probe.m_RushSpeed = rushSpeed; probe.m_ProbeHz = rate;
        const bool expectedChain = combo == 1 && (speed == 1.0f || speed == 1.6f);
        const bool expectedContact = expectedChain && rate == 30 && rushSpeed == 0.0f && (contact == 1 || contact == 3 || contact == 4);
        if (probe.IsChainSpeedProbe() != expectedChain || probe.IsComboContactProbe() != expectedContact) return 1;
    }
    return 0;
}
'@
$body = $source.Substring($begin, $end - $begin).Replace('bool IsChainSpeedProbe()', 'bool Probe::IsChainSpeedProbe()').Replace('bool IsComboContactProbe()', 'bool Probe::IsComboContactProbe()')
$temp = Join-Path $env:TEMP ('senzan-probe-contact-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $body + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config probe contact selection test passed"
}
