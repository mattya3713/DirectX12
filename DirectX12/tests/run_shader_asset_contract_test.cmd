@echo off
rem ShaderAssetContractTest単体テストのビルドと実行(実行場所はDirectX12\に固定).
chcp 65001 >nul
setlocal
cd /d "%~dp0.."

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -property installationPath`) do set "VSROOT=%%i"
if not exist "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" (
	echo vcvars64.bat not found under "%VSROOT%"
	exit /b 1
)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1

cl /nologo /EHsc /std:c++20 /utf-8 /W4 tests\ShaderAssetContractTest.cpp /Fe:tests\ShaderAssetContractTest.exe
if errorlevel 1 exit /b 1
tests\ShaderAssetContractTest.exe
