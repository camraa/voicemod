@echo off
rem Compile Camra Voice sous Windows avec MinGW-w64 (g++).
rem   BUILD.bat            -> out\Camra Voice.exe
rem   BUILD.bat installer  -> + out\Camra Voice Setup.exe (NSIS requis)
rem g++ et git sont installes automatiquement avec winget s'ils manquent.
rem Outils : winget install BrechtSanders.WinLibs.POSIX.UCRT   (g++)
rem          winget install Git.Git                            (git)
rem          winget install NSIS.NSIS                          (installateur, optionnel)
setlocal
chcp 65001 >nul
cd /d "%~dp0"
set IMGUI_REV=d3b36a875f0f7e7446b99606ca3d6df27b7dad7a
rem code commun (camraa/camra-ui)
set CAMRA_UI_REV=b949327eca42649ec60c147a1c2f6c933d2ff566
set RNNOISE_REV=6cbfd53eb348a8d394e0757b4025c6ded34eb2b6
rem ---- compilateur g++ (MinGW-w64) : installe automatiquement s'il manque
where g++ >nul 2>nul && goto :havegcc
call :findgcc
if defined GCCBIN goto :setgcc
echo == Compilateur g++ absent : installation de MinGW-w64 avec winget (quelques minutes)...
winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT --accept-source-agreements --accept-package-agreements
call :findgcc
if not defined GCCBIN (echo [ERREUR] g++ toujours introuvable. Ferme cette fenetre et relance BUILD.bat. & goto :fin)
:setgcc
set "PATH=%GCCBIN%;%PATH%"
:havegcc
rem ---- git (pour telecharger Dear ImGui) : installe automatiquement s'il manque
where git >nul 2>nul && goto :havegit
if not exist "%ProgramFiles%\Git\cmd\git.exe" (
  echo == git absent : installation avec winget...
  winget install -e --id Git.Git --accept-source-agreements --accept-package-agreements
)
if not exist "%ProgramFiles%\Git\cmd\git.exe" (echo [ERREUR] git introuvable. Ferme cette fenetre et relance BUILD.bat. & goto :fin)
set "PATH=%ProgramFiles%\Git\cmd;%PATH%"
:havegit
set FLAGS=-O2 -std=c++20 -DUNICODE -D_UNICODE -DNDEBUG -Ithird_party/imgui -Ithird_party/imgui/backends -Ithird_party/camra-ui -Ithird_party/rnnoise/include -Isrc
set "MAKENSIS=%ProgramFiles(x86)%\NSIS\makensis.exe"
set LIBS=-ld3d11 -ldxgi -ld3dcompiler -lwinmm -ldwmapi -lgdi32 -luser32 -limm32 -lshell32 -ladvapi32 -lole32 -loleaut32 -lcomdlg32 -lmfuuid -luuid -lpropsys -lwinhttp -lversion -lbcrypt

if not exist third_party\imgui\imgui.h (
  echo == Telechargement de Dear ImGui
  mkdir third_party\imgui 2>nul
  git -C third_party\imgui init -q || goto :err
  git -C third_party\imgui fetch -q --depth 1 https://github.com/ocornut/imgui.git %IMGUI_REV% || goto :err
  git -C third_party\imgui checkout -q FETCH_HEAD || goto :err
)
set "CUR_UI="
if exist third_party\camra-ui\.rev set /p CUR_UI=<third_party\camra-ui\.rev
if not "%CUR_UI%"=="%CAMRA_UI_REV%" (
  echo == Telechargement de camra-ui ^(code commun^)
  if exist third_party\camra-ui rmdir /s /q third_party\camra-ui
  mkdir third_party\camra-ui 2>nul
  git -C third_party\camra-ui init -q || goto :err
  git -C third_party\camra-ui fetch -q --depth 1 https://github.com/camraa/camra-ui.git %CAMRA_UI_REV% || goto :err
  git -C third_party\camra-ui checkout -q FETCH_HEAD || goto :err
  >third_party\camra-ui\.rev echo %CAMRA_UI_REV%
)
if not exist third_party\rnnoise\include\rnnoise.h (
  echo == Telechargement de RNNoise
  mkdir third_party\rnnoise 2>nul
  git -C third_party\rnnoise init -q || goto :err
  git -C third_party\rnnoise fetch -q --depth 1 https://github.com/xiph/rnnoise.git %RNNOISE_REV% || goto :err
  git -C third_party\rnnoise checkout -q FETCH_HEAD || goto :err
)
if not exist out mkdir out
if not exist obj mkdir obj
for %%f in (denoise rnn rnn_data pitch kiss_fft celt_lpc rnn_reader) do (
  if not exist obj\rn_%%f.o gcc -O2 -Ithird_party\rnnoise\include -Ithird_party\rnnoise\src -c third_party\rnnoise\src\%%f.c -o obj\rn_%%f.o || goto :err
)
if not exist obj\imgui.o g++ %FLAGS% -c third_party\imgui\imgui.cpp -o obj\imgui.o || goto :err
if not exist obj\imgui_draw.o g++ %FLAGS% -c third_party\imgui\imgui_draw.cpp -o obj\imgui_draw.o || goto :err
if not exist obj\imgui_tables.o g++ %FLAGS% -c third_party\imgui\imgui_tables.cpp -o obj\imgui_tables.o || goto :err
if not exist obj\imgui_widgets.o g++ %FLAGS% -c third_party\imgui\imgui_widgets.cpp -o obj\imgui_widgets.o || goto :err
if not exist obj\imgui_impl_win32.o g++ %FLAGS% -c third_party\imgui\backends\imgui_impl_win32.cpp -o obj\imgui_impl_win32.o || goto :err
if not exist obj\imgui_impl_dx11.o g++ %FLAGS% -c third_party\imgui\backends\imgui_impl_dx11.cpp -o obj\imgui_impl_dx11.o || goto :err
windres -I src src\app.rc -O coff -o obj\app_res.o || goto :err
g++ %FLAGS% -municode -mwindows -c src\main.cpp -o obj\main.o || goto :err
g++ -municode -mwindows -static -s obj\main.o obj\app_res.o obj\imgui.o obj\imgui_draw.o obj\imgui_tables.o obj\imgui_widgets.o obj\imgui_impl_win32.o obj\imgui_impl_dx11.o obj\rn_denoise.o obj\rn_rnn.o obj\rn_rnn_data.o obj\rn_pitch.o obj\rn_kiss_fft.o obj\rn_celt_lpc.o obj\rn_rnn_reader.o -o "out\Camra Voice.exe" %LIBS% || goto :err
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
exit /b

rem Cherche g++ installe par winget (WinLibs), MSYS2 ou dans C:\mingw64
:findgcc
set "GCCBIN="
set "WGP=%LOCALAPPDATA%\Microsoft\WinGet\Packages"
if exist "%WGP%" for /f "delims=" %%D in ('dir /b /ad "%WGP%" ^| findstr /b /i "BrechtSanders.WinLibs"') do if exist "%WGP%\%%D\mingw64\bin\g++.exe" set "GCCBIN=%WGP%\%%D\mingw64\bin"
if not defined GCCBIN if exist "C:\msys64\ucrt64\bin\g++.exe" set "GCCBIN=C:\msys64\ucrt64\bin"
if not defined GCCBIN if exist "C:\mingw64\bin\g++.exe" set "GCCBIN=C:\mingw64\bin"
exit /b
