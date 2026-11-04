$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\00_Scene\Ex_Test\MotionCompare\PlayerAnimationProbeScene.h'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('void CompleteFrame()')
$end = $source.IndexOf("`n`tMainScene m_Main;", $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'Probe completion function not found' }
$prefix = @'
#include <cmath>
enum class eTurnCase { None, Turn };
enum class eStopCase { None, Stop };
enum class eComboProbe { None, Normal, Priority };
enum class eBossAttackProbe { None, Attack };
enum class eCombatEntry { None, Entry };
struct Probe {
    bool m_Rendered = true, m_TurnStarted = false, m_FootInspection = false, m_CombatDodge = false;
    bool m_ParryInspection = false, m_DodgeInspection = false, m_IsComputeLongRun = false;
    bool m_Finished = false, m_CompletionPending = false;
    unsigned int m_Frame = 0, m_ProbeHz = 30, m_StopFrame = 27, diagnostics = 0;
    double m_TurnElapsed = 0, m_TurnStartTime = 0;
    float m_RushSpeed = 0;
    eTurnCase m_TurnCase = eTurnCase::None;
    eStopCase m_StopCase = eStopCase::None;
    eComboProbe m_ComboProbe = eComboProbe::None;
    eBossAttackProbe m_BossAttackProbe = eBossAttackProbe::None;
    eCombatEntry m_CombatEntry = eCombatEntry::None;
    bool IsPriorityProbe() const { return m_ComboProbe == eComboProbe::Priority; }
    unsigned int ComboEndFrame() const { return 200; }
    void WriteGpuDiagnostics() { ++diagnostics; }
    void CompleteFrame();
    void CompleteReference() {
        m_Rendered = false;
        ++m_Frame;
        const bool turn_done = m_TurnCase != eTurnCase::None && m_TurnStarted && (m_TurnElapsed - m_TurnStartTime) >= 0.7;
        const unsigned int stop_end = (m_ProbeHz == 30u) ? 120u : (m_StopFrame + static_cast<unsigned int>(std::ceil(1.5 * static_cast<double>(m_ProbeHz))));
        const unsigned int combo_probe_end = ComboEndFrame();
        const bool legacy_done = m_TurnCase == eTurnCase::None && m_Frame == ((m_StopCase != eStopCase::None) ? stop_end : (IsPriorityProbe() ? 32u : ((m_ComboProbe != eComboProbe::None || m_FootInspection || m_RushSpeed != 0.0f) ? combo_probe_end : (m_CombatDodge || m_ParryInspection ? 180u : (m_DodgeInspection ? 90u : 300u)))));
        const bool done = m_BossAttackProbe != eBossAttackProbe::None ? m_Frame == 270u :
            (m_CombatEntry != eCombatEntry::None ? m_Frame == 120u : (m_IsComputeLongRun ? m_Frame == 600u : (turn_done || legacy_done)));
        if (done) {
            if (m_IsComputeLongRun || m_CombatDodge) { WriteGpuDiagnostics(); }
            m_Finished = true;
            m_CompletionPending = true;
        }
    }
};
'@
$test = @'
int main() {
    constexpr unsigned int frames[] = {31, 89, 115, 116, 119, 179, 199, 269, 299, 599, 1};
    for (unsigned int flags = 0; flags < 1024; ++flags) for (unsigned int frame : frames) for (int combo = 0; combo < 3; ++combo) {
        Probe actual;
        actual.m_Frame = frame;
        actual.m_ProbeHz = (flags & 1) ? 60 : 30;
        actual.m_TurnCase = (flags & 2) ? eTurnCase::Turn : eTurnCase::None;
        actual.m_TurnStarted = (flags & 4) != 0; actual.m_TurnElapsed = (flags & 1) ? 0.6 : 0.8;
        actual.m_StopCase = (flags & 8) ? eStopCase::Stop : eStopCase::None;
        actual.m_FootInspection = (flags & 16) != 0; actual.m_RushSpeed = (flags & 32) ? 2.0f : 0.0f;
        actual.m_CombatDodge = (flags & 64) != 0; actual.m_ParryInspection = (flags & 128) != 0;
        actual.m_DodgeInspection = (flags & 256) != 0; actual.m_IsComputeLongRun = (flags & 512) != 0;
        actual.m_ComboProbe = static_cast<eComboProbe>(combo);
        for (int boss = 0; boss < 2; ++boss) for (int entry = 0; entry < 2; ++entry) {
            Probe current = actual;
            current.m_BossAttackProbe = static_cast<eBossAttackProbe>(boss);
            current.m_CombatEntry = static_cast<eCombatEntry>(entry);
            Probe reference = current;
            current.CompleteFrame(); reference.CompleteReference();
            if (current.m_Rendered != reference.m_Rendered || current.m_Frame != reference.m_Frame ||
                current.m_Finished != reference.m_Finished || current.m_CompletionPending != reference.m_CompletionPending ||
                current.diagnostics != reference.diagnostics) return 1;
        }
    }
    return 0;
}
'@
$body = $source.Substring($begin, $end - $begin).Replace('void CompleteFrame()', 'void Probe::CompleteFrame()')
$temp = Join-Path $env:TEMP ('senzan-probe-completion-' + [guid]::NewGuid().ToString('N'))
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
    Write-Output "$config probe completion comparison passed"
}
