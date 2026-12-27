@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0"
if not exist build mkdir build
clang-cl /nologo /O2 /EHsc /std:c++20 /W3 /LD ^
    src\version_proxy.cpp src\audio_logger.cpp ^
    /Fe:build\version.dll /Fo:build\ ^
    /link /DEF:src\version.def ole32.lib uuid.lib user32.lib gdi32.lib comctl32.lib
if errorlevel 1 exit /b 1
echo Built build\version.dll successfully.
