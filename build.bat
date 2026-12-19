@echo off
setlocal
cd /d "%~dp0"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VS=%%i
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul || exit /b 1
if not exist build mkdir build
set F=/nologo /std:c++17 /EHsc- /O2 /MT /W3 /utf-8 /Fobuild\
cl %F% /LD src\plugin.cpp /Febuild\OmsiBetterControl.dll /link /DEF:src\plugin.def user32.lib gdi32.lib comctl32.lib gdiplus.lib ole32.lib || exit /b 1
cl %F% test\test.cpp /Febuild\test.exe /link user32.lib gdi32.lib comctl32.lib gdiplus.lib ole32.lib || exit /b 1
cl %F% test\tttest.cpp /Febuild\tttest.exe /link user32.lib gdi32.lib comctl32.lib gdiplus.lib ole32.lib || exit /b 1
cl %F% test\loadtest.cpp /Febuild\loadtest.exe || exit /b 1
cl %F% test\preview.cpp /Febuild\preview.exe /link ole32.lib || exit /b 1
copy /y build\OmsiBetterControl.dll mod\plugins\ >nul
copy /y mod\plugins\OmsiBetterControl.opl build\ >nul
copy /y mod\plugins\OmsiBetterControl.ini build\ >nul
build\test.exe || exit /b 1
build\tttest.exe build || exit /b 1
build\loadtest.exe "%~dp0build\OmsiBetterControl.dll" || exit /b 1
build\preview.exe "%~dp0build" || exit /b 1
