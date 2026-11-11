param(
    [Parameter(Mandatory)]
    [string]$ConverterPath
)

$ErrorActionPreference = 'Stop'
$converter = (Resolve-Path -LiteralPath $ConverterPath).Path
$temp = Join-Path $env:TEMP ('senzan-converter-scan-' + [guid]::NewGuid().ToString('N'))
$encoding = [Text.Encoding]::ASCII

function New-ConversionFixture([string]$Name) {
    $root = Join-Path $temp $Name
    $model = Join-Path $root 'Data\Model'
    [IO.Directory]::CreateDirectory((Join-Path $model 'mmdl\mstc')) | Out-Null
    [IO.File]::WriteAllText((Join-Path $root 'RuntimeConverter.vcxproj'), '', $encoding)
    [IO.File]::WriteAllText((Join-Path $model 'mmdl\mstc\old.mclp'), 'previous clip', $encoding)
    Copy-Item -LiteralPath $converter -Destination (Join-Path $root 'RuntimeConverter.exe')
    return $root
}

function Write-SyntheticX([string]$Model) {
    $nested = Join-Path $Model 'X\nested'
    [IO.Directory]::CreateDirectory($nested) | Out-Null
    $modelSource = @"
xof 0303txt 0032
Frame root { Mesh { 3; 0;0;0;, 1;0;0;, 0;1;0;; 1; 3;0,1,2;;
SkinWeights { "root"; 3; 0,1,2; 1,1,1; 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1;; } } }
AnimationSet motion { Animation { { root } AnimationKey { 2; 1; 0; 3; 1,2,3;; } } }
"@
    [IO.File]::WriteAllText((Join-Path $nested 'test.X'), $modelSource, $encoding)
}

foreach ($case in 'no-inputs', 'scan-error', 'valid-x') {
    $root = New-ConversionFixture $case
    $model = Join-Path $root 'Data\Model'
    $oldClip = Join-Path $model 'mmdl\mstc\old.mclp'
    if ($case -ne 'no-inputs') { Write-SyntheticX $model }
    if ($case -eq 'scan-error') {
        [IO.File]::WriteAllText((Join-Path $model 'PMX'), 'not a directory', $encoding)
    }

    $output = & (Join-Path $root 'RuntimeConverter.exe') 2>&1 | Out-String
    $exitCode = $LASTEXITCODE
    if ($case -eq 'valid-x') {
        if ($exitCode -ne 0 -or (Test-Path -LiteralPath $oldClip) -or
            !(Test-Path -LiteralPath (Join-Path $model 'mmdl\mskin\test.mskn')) -or
            !(Test-Path -LiteralPath (Join-Path $model 'mmdl\mstc\test__motion.mclp'))) {
            throw "Valid X conversion failed ($exitCode). $output"
        }
    } else {
        $expected = if ($case -eq 'no-inputs') { 'No usable X or PMX assets' } else { 'PMX:' }
        if ($exitCode -ne 1 -or $output -notmatch [regex]::Escape($expected) -or
            [IO.File]::ReadAllText($oldClip) -ne 'previous clip' -or
            (Test-Path -LiteralPath (Join-Path $model 'mmdl\mskin'))) {
            throw "Input preflight failed for $case ($exitCode). $output"
        }
    }
    Write-Output "$case passed"
}
