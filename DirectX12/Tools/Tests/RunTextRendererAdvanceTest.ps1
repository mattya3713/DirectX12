$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\20_Render\Sprite\TextRenderer.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('void TextRenderer::DrawText2D(int FontId,')
$end = $source.IndexOf('// ローカライズキー版.', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'Text drawing function not found' }
$prefix = @'
#include <string>
#include <vector>
namespace DirectX { struct XMFLOAT4 { float x, y, z, w; }; }
struct ID3D12Resource {};
namespace MyString { std::wstring StringToWString(const std::string& Text) { return { Text.begin(), Text.end() }; } }
namespace FontLoader {
 struct Glyph { float Width, Height, OffsetX, OffsetY, AdvanceX, U0, V0, U1, V1; int AtlasIndex; };
 Glyph zero{1,1,0,0,0,0,0,1,1,0}, blank{0,0,0,0,0,0,0,1,1,-1}, normal{1,1,0,0,3,0,0,1,1,0};
 float GetLineHeight(int) { return 10; }
 const Glyph* GetGlyph(int, wchar_t Ch) { return Ch == L'a' ? &zero : Ch == L' ' ? &blank : Ch == L'?' ? nullptr : &normal; }
 ID3D12Resource* GetAtlasPage(int, int) { static ID3D12Resource atlas; return &atlas; }
}
struct SpriteRenderer {
 std::vector<float> x, y;
 void DrawSprite2DUV(ID3D12Resource*, float X, float Y, float, float, float, float, float, float, const DirectX::XMFLOAT4&) { x.push_back(X); y.push_back(Y); }
};
class TextRenderer { public: SpriteRenderer& m_Sprites; void DrawText2D(int, const std::string&, float, float, float, const DirectX::XMFLOAT4&); };
'@
$suffix = @'
int main() {
 DirectX::XMFLOAT4 color{};
 SpriteRenderer sprites{}; TextRenderer renderer{sprites};
 renderer.DrawText2D(0, "ab", 0, 0, 2, color);
 if (sprites.x.size() != 2 || sprites.x[0] != 0 || sprites.x[1] != 2) return 1;
 sprites.x.clear(); sprites.y.clear(); renderer.DrawText2D(0, " b", 0, 0, 2, color);
 if (sprites.x.size() != 1 || sprites.x[0] != 2) return 2;
 sprites.x.clear(); sprites.y.clear(); renderer.DrawText2D(0, "?b", 0, 0, 2, color);
 if (sprites.x.size() != 1 || sprites.x[0] != 2) return 3;
 sprites.x.clear(); sprites.y.clear(); renderer.DrawText2D(0, "a\nb", 0, 0, 2, color);
 if (sprites.x.size() != 2 || sprites.x[1] != 0 || sprites.y[1] != 20) return 4;
 return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-text-advance-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), $prefix + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $suffix, [Text.UTF8Encoding]::new($true))
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $batch = Join-Path $temp ($config + '.cmd')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc $flags /Fe`"$config.exe`" test.cpp`r`n@if errorlevel 1 exit /b %errorlevel%`r`n@`"$config.exe`"`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config text advance test passed"
}
