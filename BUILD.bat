@echo off
rem Compile Camra Voice sous Windows avec MinGW-w64 (g++).
rem   BUILD.bat            -> out\Camra Voice.exe
rem   BUILD.bat installer  -> + out\Camra Voice Setup.exe (NSIS requis)
rem Outils : winget install BrechtSanders.WinLibs.POSIX.UCRT   (g++)
rem          winget install Git.Git                            (git)
rem          winget install NSIS.NSIS                          (installateur, optionnel)
setlocal
chcp 65001 >nul
cd /d "%~dp0"
set IMGUI_REV=d3b36a875f0f7e7446b99606ca3d6df27b7dad7a
where g++ >nul 2>nul || (echo [ERREUR] g++ introuvable. Installe MinGW-w64 : winget install BrechtSanders.WinLibs.POSIX.UCRT & goto :fin)
where git >nul 2>nul || (echo [ERREUR] git introuvable. Installe-le : winget install Git.Git & goto :fin)
set FLAGS=-O2 -std=c++20 -DUNICODE -D_UNICODE -DNDEBUG -Ithird_party/imgui -Ithird_party/imgui/backends -Isrc
set "MAKENSIS=%ProgramFiles(x86)%\NSIS\makensis.exe"
set LIBS=-ld3d11 -ldxgi -ld3dcompiler -lwinmm -ldwmapi -lgdi32 -luser32 -limm32 -lshell32 -ladvapi32 -lole32 -loleaut32 -lcomdlg32 -lmfplat -lmfreadwrite -lmfuuid -luuid -lpropsys

if not exist third_party\imgui\imgui.h (
  echo == Telechargement de Dear ImGui
  mkdir third_party\imgui 2>nul
  git -C third_party\imgui init -q || goto :err
  git -C third_party\imgui fetch -q --depth 1 https://github.com/ocornut/imgui.git %IMGUI_REV% || goto :err
  git -C third_party\imgui checkout -q FETCH_HEAD || goto :err
)
if not exist out mkdir out
if not exist obj mkdir obj
if not exist obj\imgui.o g++ %FLAGS% -c third_party\imgui\imgui.cpp -o obj\imgui.o || goto :err
if not exist obj\imgui_draw.o g++ %FLAGS% -c third_party\imgui\imgui_draw.cpp -o obj\imgui_draw.o || goto :err
if not exist obj\imgui_tables.o g++ %FLAGS% -c third_party\imgui\imgui_tables.cpp -o obj\imgui_tables.o || goto :err
if not exist obj\imgui_widgets.o g++ %FLAGS% -c third_party\imgui\imgui_widgets.cpp -o obj\imgui_widgets.o || goto :err
if not exist obj\imgui_impl_win32.o g++ %FLAGS% -c third_party\imgui\backends\imgui_impl_win32.cpp -o obj\imgui_impl_win32.o || goto :err
if not exist obj\imgui_impl_dx11.o g++ %FLAGS% -c third_party\imgui\backends\imgui_impl_dx11.cpp -o obj\imgui_impl_dx11.o || goto :err
windres -I src src\app.rc -O coff -o obj\app_res.o || goto :err
g++ %FLAGS% -municode -mwindows -c src\main.cpp -o obj\main.o || goto :err
g++ -municode -mwindows -static -s obj\main.o obj\app_res.o obj\imgui.o obj\imgui_draw.o obj\imgui_tables.o obj\imgui_widgets.o obj\imgui_impl_win32.o obj\imgui_impl_dx11.o -o "out\Camra Voice.exe" %LIBS% || goto :err
echo == OK : out\Camra Voice.exe

if /i not "%1"=="installer" goto :fin
if not exist "%MAKENSIS%" (echo [ERREUR] NSIS introuvable : winget install NSIS.NSIS & goto :fin)
"%MAKENSIS%" /V2 /INPUTCHARSET UTF8 installer\CamraVoice.nsi || goto :err
echo == OK : out\Camra Voice Setup.exe
goto :fin
:err
echo [ERREUR] La compilation a echoue.
:fin
pause
