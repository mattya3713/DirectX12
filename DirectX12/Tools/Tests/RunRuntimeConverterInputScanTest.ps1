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

foreach ($case in 'no-inputs', 'scan-error', 'invalid-x', 'locked-clip', 'locked-obsolete', 'valid-x') {
    $root = New-ConversionFixture $case
    $model = Join-Path $root 'Data\Model'
    $oldClip = Join-Path $model 'mmdl\mstc\old.mclp'
    if ($case -ne 'no-inputs') { Write-SyntheticX $model }
    if ($case -eq 'scan-error') {
        [IO.File]::WriteAllText((Join-Path $model 'PMX'), 'not a directory', $encoding)
    }

    $modelOutput = Join-Path $model 'mmdl\mskin\test.mskn'
    $clipOutput = Join-Path $model 'mmdl\mstc\test__motion.mclp'
    if ($case -in 'invalid-x', 'locked-clip', 'locked-obsolete', 'valid-x') {
        [IO.Directory]::CreateDirectory((Split-Path $modelOutput)) | Out-Null
        [IO.File]::WriteAllText($modelOutput, 'previous model', $encoding)
        [IO.File]::WriteAllText($clipOutput, 'previous motion', $encoding)
    }
    if ($case -eq 'invalid-x') {
        [IO.File]::WriteAllText((Join-Path $model 'X\broken.x'), 'not an X model', $encoding)
    }

    if ($case -eq 'locked-obsolete') {
        Copy-Item -LiteralPath (Join-Path $model 'X\nested\test.X') -Destination (Join-Path $model 'X\fresh.X')
    }

    $lock = if ($case -eq 'locked-clip') {
        [IO.File]::Open($clipOutput, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
    } elseif ($case -eq 'locked-obsolete') {
        [IO.File]::Open($oldClip, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
    }
    try {
        $output = & (Join-Path $root 'RuntimeConverter.exe') 2>&1 | Out-String
        $exitCode = $LASTEXITCODE
    } finally {
        if ($lock) { $lock.Dispose() }
    }
    if ($case -eq 'valid-x') {
        if ($exitCode -ne 0 -or (Test-Path -LiteralPath $oldClip) -or
            [IO.File]::ReadAllText($modelOutput, $encoding) -eq 'previous model' -or
            [IO.File]::ReadAllText($clipOutput, $encoding) -eq 'previous motion') {
            throw "Valid X conversion failed ($exitCode). $output"
        }
    } elseif ($case -in 'locked-clip', 'locked-obsolete') {
        if ($exitCode -ne 1 -or $output -notmatch 'could not be placed' -or
            (Test-Path -LiteralPath (Join-Path $model 'mmdl\mskin\fresh.mskn')) -or
            (Test-Path -LiteralPath (Join-Path $model 'mmdl\mstc\fresh__motion.mclp')) -or
            [IO.File]::ReadAllText($modelOutput, $encoding) -ne 'previous model' -or
            [IO.File]::ReadAllText($clipOutput, $encoding) -ne 'previous motion' -or
            [IO.File]::ReadAllText($oldClip, $encoding) -ne 'previous clip') {
            throw "Publication failure changed existing assets ($exitCode). $output"
        }
    } elseif ($case -eq 'invalid-x') {
        if ($exitCode -ne 1 -or $output -notmatch 'broken\.x' -or
            [IO.File]::ReadAllText($modelOutput) -ne 'previous model' -or
            [IO.File]::ReadAllText($clipOutput) -ne 'previous motion' -or
            [IO.File]::ReadAllText($oldClip) -ne 'previous clip') {
            throw "Conversion failure changed existing assets ($exitCode). $output"
        }
    } else {
        $expected = if ($case -eq 'no-inputs') { 'No usable X or PMX assets' } else { 'PMX:' }
        if ($exitCode -ne 1 -or $output -notmatch [regex]::Escape($expected) -or
            [IO.File]::ReadAllText($oldClip) -ne 'previous clip' -or
            (Test-Path -LiteralPath (Join-Path $model 'mmdl\mskin'))) {
            throw "Input preflight failed for $case ($exitCode). $output"
        }
    }
    if (Get-ChildItem -LiteralPath (Join-Path $model 'mmdl') -Directory -Filter '.runtime-converter-*') {
        throw "Workspace left behind after $case."
    }
    Write-Output "$case passed"
}
