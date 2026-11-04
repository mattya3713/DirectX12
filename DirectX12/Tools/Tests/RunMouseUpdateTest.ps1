$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\50_Input\Mouse\Mouse.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('void Mouse::Update()')
$end = $source.IndexOf('void Mouse::CenterMouseCursor()', $begin)
$boundsBegin = $source.IndexOf('bool Mouse::IsCursorInWindow()')
$boundsEnd = $source.IndexOf('bool Mouse::IsCursorInRegion(', $boundsBegin)
$wrapBegin = $source.IndexOf('void Mouse::WrapCursorInScreen()')
$wrapEnd = $source.IndexOf('bool Mouse::IsCursorInWindow()', $wrapBegin)
if ($begin -lt 0 -or $end -le $begin -or $boundsBegin -lt 0 -or $boundsEnd -le $boundsBegin -or $wrapBegin -lt 0 -or $wrapEnd -le $wrapBegin) { throw 'Mouse update, wrap or bounds method not found' }
$prefix = @'
struct POINT { long x = 0; long y = 0; };
struct RECT { long left = 0; long top = 0; long right = 10; long bottom = 20; };
struct Delta { float x = 0; float y = 0; };
bool cursorOk = true, convertOk = true;
constexpr int TRUE = 1;
constexpr int SM_CXSCREEN = 0, SM_CYSCREEN = 1;
int cursorCalls = 0, cursorX = -1, cursorY = -1;
int GetSystemMetrics(int index) { return index == SM_CXSCREEN ? 100 : 50; }
void SetCursorPos(int x, int y) { ++cursorCalls; cursorX = x; cursorY = y; }
int GetForegroundWindow() { return 1; }
void ShowCursor(int) {}
bool GetCursorPos(POINT* point) { if (!cursorOk) return false; *point = {10, 20}; return true; }
bool ScreenToClient(int, POINT* point) { if (!convertOk) return false; point->x -= 2; point->y -= 3; return true; }
bool GetClientRect(int, RECT* rect) { *rect = {}; return true; }
struct Mouse {
    int m_hWnd = 1;
    bool m_IsShowCursor = true;
    POINT m_NowMousePoint{2, 4}, m_PastMousePoint{}, m_NowClientMousePoint{2, 4}, m_PastClientMousePoint{};
    Delta m_ClientCursorDelta{};
    static void Update();
    static bool IsCursorInWindow();
    static void WrapCursorInScreen();
};
Mouse* instance = nullptr;
struct ServiceLocator { template<class T> static T* Get() { return instance; } };
'@
$test = @'
int main() {
    Mouse mouse{}; instance = &mouse;
    Mouse::Update();
    if (mouse.m_NowMousePoint.x != 10 || mouse.m_NowClientMousePoint.x != 8 ||
        mouse.m_ClientCursorDelta.x != 6 || mouse.m_ClientCursorDelta.y != 13) return 1;
    cursorOk = false;
    Mouse::Update();
    if (mouse.m_NowMousePoint.x != 10 || mouse.m_NowClientMousePoint.x != 8 ||
        mouse.m_ClientCursorDelta.x != 0 || mouse.m_ClientCursorDelta.y != 0) return 2;
    cursorOk = true; convertOk = false;
    mouse.m_ClientCursorDelta = {1, 1};
    Mouse::Update();
    if (mouse.m_NowMousePoint.x != 10 || mouse.m_NowClientMousePoint.x != 8 ||
        mouse.m_ClientCursorDelta.x != 0 || mouse.m_ClientCursorDelta.y != 0) return 3;
    mouse.m_NowClientMousePoint = {0, 0};
    if (!Mouse::IsCursorInWindow()) return 4;
    mouse.m_NowClientMousePoint = {9, 19};
    if (!Mouse::IsCursorInWindow()) return 5;
    mouse.m_NowClientMousePoint = {10, 19};
    if (Mouse::IsCursorInWindow()) return 6;
    mouse.m_NowClientMousePoint = {9, 20};
    if (Mouse::IsCursorInWindow()) return 7;
    mouse.m_NowClientMousePoint = {-1, 0};
    if (Mouse::IsCursorInWindow()) return 8;
    mouse.m_NowMousePoint = {25, 25};
    Mouse::WrapCursorInScreen();
    if (cursorCalls != 0) return 9;
    mouse.m_NowMousePoint = {0, 49};
    Mouse::WrapCursorInScreen();
    if (cursorCalls != 1 || cursorX != 99 || cursorY != 0) return 10;
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-mouse-update-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $source.Substring($wrapBegin, $wrapEnd - $wrapBegin) + "`r`n" + $source.Substring($boundsBegin, $boundsEnd - $boundsBegin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config mouse update test passed"
}
