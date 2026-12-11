@echo off
setlocal
cd /d "%~dp0"

echo ==================================================
echo  ASCII Door - Windows 11 Terminal Build
echo ==================================================

echo.
if not exist "ascii_door_windows.cpp" goto missing_source
if not exist "assets.h" goto missing_assets

rem Add MSYS2 UCRT64 to PATH when it uses the default installation folder.
if exist "C:\msys64\ucrt64\bin\g++.exe" set "PATH=C:\msys64\ucrt64\bin;%PATH%"

rem Prefer MSVC when it is available in the current terminal.
where cl >nul 2>nul
if not errorlevel 1 goto use_msvc

rem Otherwise use MinGW-w64 GCC.
where g++ >nul 2>nul
if errorlevel 1 goto no_compiler
goto use_gcc

:use_msvc
echo Using Microsoft C++ compiler...
cl /nologo /O2 /std:c++17 /EHsc /D_CRT_SECURE_NO_WARNINGS ascii_door_windows.cpp /Fe:ascii_door.exe
if errorlevel 1 goto build_failed
goto build_success

:use_gcc
echo Using MinGW-w64 GCC...
g++ -O2 -std=c++17 -Wall -Wextra -static -static-libgcc -static-libstdc++ ascii_door_windows.cpp -o ascii_door.exe -lwinmm
if errorlevel 1 goto build_failed
goto build_success

:missing_source
echo ERROR: ascii_door_windows.cpp was not found in this folder.
echo Keep this BAT file beside ascii_door_windows.cpp.
exit /b 1

:missing_assets
echo ERROR: assets.h was not found.
echo Keep your original assets.h beside ascii_door_windows.cpp.
exit /b 1

:no_compiler
echo ERROR: No C++ compiler was found.
echo Install MSYS2 UCRT64 GCC, or open a Visual Studio Developer Command Prompt.
pause
exit /b 1

:build_failed
echo.
echo BUILD FAILED. Read the compiler error above.
pause
exit /b 1

:build_success
echo.
echo BUILD SUCCESS: ascii_door.exe
echo.
where ffmpeg >nul 2>nul
if errorlevel 1 goto ffmpeg_missing
echo FFmpeg was found in PATH.
echo.
echo Run directly in this terminal:
echo   ascii_door.exe
echo.
echo The program will use door_lirik.mp4 automatically if that file exists.
echo No MP4 video will be generated.
goto finish

:ffmpeg_missing
echo WARNING: ffmpeg.exe was not found in PATH.
echo The terminal animation can run silently, but soundtrack playback needs FFmpeg.

goto finish

:finish
echo.
pause
exit /b 0
