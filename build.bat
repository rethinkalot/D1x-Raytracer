@echo off
rem PARITY TEST BUILD: D1X Raytracer (D1Rsp) from C:\Games\D1sRestore.
rem Deploys only to C:\Games\D1xR3 as D1x-RayTracer-Slikenet1.2.exe (never the real testbenches).
rem Everything below lives only in this process (setlocal). Nothing touches the
rem Windows/user env, global PATH, or the MSYS2 MinGW toolchain used by D1s/D2s.
rem Uses D2sRestore's portable toolchain (MSVC, cmake, ninja, vcpkg) instead of a second copy.
setlocal
set "ROOT=%~dp0"
set "T=C:\Games\D2sRestore\toolchain"
set "PRESET=directx12-win-release"
set "OUT=%ROOT%out\build\%PRESET%\D1Rsp"
set "DEPLOY=C:\Games\D1xR3"
set "EXE=D1x-RayTracer-Slikenet1.2.exe"

rem Minimal PATH: Windows + Git (vcpkg registry) + local cmake/ninja. No mingw64.
set "PATH=%SystemRoot%\System32;%SystemRoot%;%SystemRoot%\System32\WindowsPowerShell\v1.0;C:\Program Files\Git\cmd;%T%\cmake\bin;%T%\ninja"
call "%T%\msvc\setup_x64.bat" || goto :fail

set "VCPKG_ROOT=%T%\vcpkg"
set "VCPKG_DISABLE_METRICS=1"
set "VCPKG_DOWNLOADS=%T%\vcpkg-cache\downloads"
set "VCPKG_DEFAULT_BINARY_CACHE=%T%\vcpkg-cache\binary"
set "X_VCPKG_REGISTRIES_CACHE=%T%\vcpkg-cache\registries"
set "VCPKG_OVERLAY_TRIPLETS=%T%\triplets"
set "VCPKG_DEFAULT_TRIPLET=x64-windows-d2rs"
set "VCPKG_DEFAULT_HOST_TRIPLET=x64-windows-d2rs"

cd /d "%ROOT%"

rem Keep what was tuned in the testbench: newer light settings, render profiles and material
rem files there are pulled back into the source first, so this build ships them and later builds
rem keep them. That includes gamer.vars: the profile saved in the game is the one shipped (RETHINK 2026-12-06).
if exist "%DEPLOY%\lights" robocopy "%DEPLOY%\lights" "%ROOT%D1Rsp\lights" /E /XO /NJH /NJS /NDL /NP /NFL
if errorlevel 8 goto :fail
if exist "%DEPLOY%\assets\render_presets" robocopy "%DEPLOY%\assets\render_presets" "%ROOT%D1Rsp\assets\render_presets" *.vars /XO /XF .vars /NJH /NJS /NDL /NP /NFL
if errorlevel 8 goto :fail
rem The render settings as last adjusted in the game ship as the RTX-X profile (RETHINK 2026-12-06).
if exist "%DEPLOY%\render_settings.vars" copy /Y "%DEPLOY%\render_settings.vars" "%ROOT%D1Rsp\assets\render_presets\RTX-X.vars" >nul
if exist "%DEPLOY%\assets\textures" robocopy "%DEPLOY%\assets\textures" "%ROOT%D1Rsp\assets\textures" *.material /S /XO /NJH /NJS /NDL /NP /NFL
if errorlevel 8 goto :fail
rem Texture images too (RETHINK 2026-12-06: a build never undoes anything done in the game folder).
rem The Basecolors browse copy stays in the testbench only.
rem New-pilot template (RETHINK 2026-12-06: "my ingame settings default for any user profile starting off"):
rem his own pilot "re" becomes Players\~default.plx + ~default-<pack>.rtpilot, read by every new pilot (menu.c).
if not exist "%ROOT%D1Rsp\Players" mkdir "%ROOT%D1Rsp\Players"
if exist "%DEPLOY%\Players\re.plx" copy /Y "%DEPLOY%\Players\re.plx" "%ROOT%D1Rsp\Players\~default.plx" >nul
for %%P in (RTX-X Original) do if exist "%DEPLOY%\Players\re-RTX-X.rtpilot" copy /Y "%DEPLOY%\Players\re-RTX-X.rtpilot" "%ROOT%D1Rsp\Players\~default-%%P.rtpilot" >nul
if exist "%DEPLOY%\assets\textures" robocopy "%DEPLOY%\assets\textures" "%ROOT%D1Rsp\assets\textures" *_basecolor.png *_emissive.png *_normal.png *_metallic.png *_roughness.png *.dds /S /XO /XD Basecolors /XF "* *" /NJH /NJS /NDL /NP /NFL
if errorlevel 8 goto :fail

cmake --preset %PRESET% -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -DCMAKE_MAKE_PROGRAM="%T%\ninja\ninja.exe" -DVCPKG_TARGET_TRIPLET=x64-windows-d2rs -DVCPKG_HOST_TRIPLET=x64-windows-d2rs || goto :fail
cmake --build "out\build\%PRESET%" -- -j10 -k 0 || goto :fail
if not exist "%OUT%\descent1.exe" (
  echo Build completed, but no expected executable was found. 1>&2
  goto :fail
)

taskkill /F /IM %EXE% >nul 2>&1
timeout /t 1 /nobreak >nul
rem Copy game files only; never deletes anything already in the testbench (game data).
robocopy "%OUT%" "%DEPLOY%" /E /NJH /NJS /NDL /NP /XD CMakeFiles /XF *.cmake *.ninja *.obj *.lib *.exp *.ilk descent1.exe *.material
if errorlevel 8 goto :fail
rem Material files: only new ones, or ones newer in the build than in the testbench (/XO). A setting saved in the
rem editor while this build was compiling is newer than the build's copy, so it is never overwritten.
robocopy "%OUT%\assets\textures" "%DEPLOY%\assets\textures" *.material /S /XO /NJH /NJS /NDL /NP /NFL
if errorlevel 8 goto :fail
if exist "%ROOT%D1Rsp\lights" robocopy "%ROOT%D1Rsp\lights" "%DEPLOY%\lights" /E /NJH /NJS /NDL /NP /NFL
if errorlevel 8 goto :fail
if exist "%ROOT%D1Rsp\Players" robocopy "%ROOT%D1Rsp\Players" "%DEPLOY%\Players" ~default* /NJH /NJS /NDL /NP /NFL
if errorlevel 8 goto :fail
rem Add-on data that ships with the source (HD menus/fonts/briefing, HUD, sounds); the game's own HOG/PIG are not in it.
if exist "%ROOT%D1Rsp\Data" robocopy "%ROOT%D1Rsp\Data" "%DEPLOY%\Data" *.dxa /NJH /NJS /NDL /NP /NFL
if errorlevel 8 goto :fail
copy /Y "%OUT%\descent1.exe" "%DEPLOY%\%EXE%" >nul || goto :fail
echo Confirm Complete
exit /b 0

:fail
echo D1x-Raytracer parity build FAILED 1>&2
exit /b 1
