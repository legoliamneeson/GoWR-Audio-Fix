@echo off
call build.cmd || exit /b 1
if not exist build\diag-test mkdir build\diag-test
copy /y build\version.dll build\diag-test\ >nul
powershell -NoProfile -Command "(Get-Content GoWRAudioFix.ini).Replace('LogFile=0','LogFile=1').Replace('DialogueDiagnostics=0','DialogueDiagnostics=1') | Set-Content build\diag-test\GoWRAudioFix.ini -Encoding ascii"
cd build\diag-test
clang-cl /nologo /O2 /EHsc /std:c++20 ..\..\src\test_dialogue.cpp /link ole32.lib uuid.lib user32.lib gdi32.lib comctl32.lib || exit /b 1
test_dialogue.exe || exit /b 1
clang-cl /nologo /O2 /EHsc /std:c++20 ..\..\src\test_smoke.cpp /link ole32.lib uuid.lib version.lib || exit /b 1
set GOWR_AUDIOLOG_ALWAYS=1
test_smoke.exe || exit /b 1
findstr /C:"GoWR Audio Fix & Logger v2.15 attached" GoWRAudioLog.log || exit /b 1
