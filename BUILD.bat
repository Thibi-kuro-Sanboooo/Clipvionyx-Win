@echo off
setlocal EnableExtensions DisableDelayedExpansion
cd /d "%~dp0" || goto :fail
set "ROOT=%CD%"
set "LOG=%CD%\BUILD.log"
set "MAP="
set "NAME=Clipvionyx-v0.14.0-Preview"
set "DEST=%NAME%"
if exist "%DEST%" set "DEST=%NAME%-%RANDOM%"
if exist "%DEST%.zip" set "DEST=%NAME%-%RANDOM%"
echo Clipvionyx v0.14.0 Preview - Windows x64 > "%LOG%"
echo Checking Visual Studio, SDK, CMake, Ninja and SQLite...
if not exist "vendor\sqlite.zip" (
 echo Missing vendor\sqlite.zip. Extract the complete BuildKit.>> "%LOG%"
 goto :fail
)
rem Use a temporary local alias for non-ASCII paths. No data is moved.
powershell.exe -NoProfile -NonInteractive -Command "if ($env:ROOT -match '[^\x00-\x7f]') {exit 1}"
if errorlevel 1 (
 for %%L in (Z Y X W V U T S R Q P) do if not defined MAP (
   subst %%L: "%ROOT%" >> "%LOG%" 2>&1 && set "MAP=%%L:"
 )
 if not defined MAP (
   echo No free drive alias. Extract to a short ASCII path.>> "%LOG%"
   goto :fail
 )
)
if defined MAP cd /d "%MAP%\" || goto :fail
echo Building and running tests. Please wait...
call :compile >> "%LOG%" 2>&1
if errorlevel 1 goto :fail
call :unmap
echo Completed: "%ROOT%\%DEST%"
echo Runtime: "%ROOT%\%DEST%.zip"
if not defined CLIP_UNATTENDED pause
exit /b 0

:compile
if not exist build mkdir build || exit /b 1
set "TEMP=%CD%\build"
set "TMP=%TEMP%"
set "VSROOT="
set "FINDER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%FINDER%" (
 echo Missing Visual Studio 2022 Build Tools and vswhere.
 exit /b 2
)
for /f "usebackq tokens=*" %%i in (`"%FINDER%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT (
 echo Missing Visual Studio C++ x64 tools or C++ CMake tools.
 exit /b 3
)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" 10.0.26100.0 -vcvars_ver=14.44 || exit /b 4
if not exist "%WindowsSdkDir%Include\10.0.26100.0\um\Windows.h" (
 echo Missing Windows SDK 10.0.26100.0
 exit /b 5
)
set "PATH=%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
where cl.exe && where cmake.exe && where ninja.exe || exit /b 6
cmake --fresh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release || exit /b 7
cmake --build build -j 2 || exit /b 8
ctest --test-dir build --verbose --output-on-failure -E core_scale || exit /b 9
if exist "%DEST%" exit /b 10
mkdir "%DEST%" || exit /b 11
copy /y "build\src\windows\Clipvionyx.exe" "%DEST%\" || exit /b 12
copy /y "packaging\README.txt" "%DEST%\" || exit /b 13
copy /y "packaging\UNICODE-LICENSE.txt" "%DEST%\" || exit /b 13
powershell.exe -NoProfile -NonInteractive -Command "$ErrorActionPreference='Stop'; Add-Type -AssemblyName System.IO.Compression.FileSystem; $p=Join-Path $env:ROOT $env:DEST; $z=$p+'.zip.pending'; [IO.Compression.ZipFile]::CreateFromDirectory($p,$z,[IO.Compression.CompressionLevel]::Optimal,$true); $ar=[IO.Compression.ZipFile]::OpenRead($z); try { $want=@('Clipvionyx.exe','README.txt','UNICODE-LICENSE.txt'); $seen=@{}; $sha=[Security.Cryptography.SHA256]::Create(); try { foreach($e in $ar.Entries){ if($e.FullName -ceq ($env:DEST+'/')){continue}; $n=$e.Name; if($want -cnotcontains $n -or $seen.ContainsKey($n) -or $e.FullName -cne ($env:DEST+'/'+$n)){throw 'Unexpected ZIP entry'}; $s=$e.Open(); try{$a=[BitConverter]::ToString($sha.ComputeHash($s))}finally{$s.Dispose()}; $src=[IO.File]::OpenRead((Join-Path $p $n)); try{$b=[BitConverter]::ToString($sha.ComputeHash($src))}finally{$src.Dispose()}; if($a -ne $b){throw 'ZIP member mismatch'}; $seen[$n]=$true }; if($seen.Count -ne $want.Count){throw 'Missing runtime files'} }finally{$sha.Dispose()} }finally{$ar.Dispose()}; [IO.File]::Move($z,($p+'.zip')); [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($p+'.zip'))).Replace('-','')" || exit /b 14
exit /b 0

:unmap
cd /d "%ROOT%"
if defined MAP subst "%MAP%" /D
exit /b 0

:fail
call :unmap
echo Build failed. Required: MSVC 14.44 x64, SDK 10.0.26100.0 and VS CMake + Ninja.
echo Log: "%LOG%"
powershell.exe -NoProfile -NonInteractive -Command "Get-Content -LiteralPath $env:LOG -Tail 22"
if not defined CLIP_UNATTENDED pause
exit /b 1
