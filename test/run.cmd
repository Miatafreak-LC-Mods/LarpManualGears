@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0.."
if not exist build mkdir build
cl /nologo /std:c++17 /EHsc /MT /W3 /I sdk\inc /I src test\bindtest.cpp /Fobuild\ /Febuild\bindtest.exe /link sdk\lib\ViceHook.lib user32.lib gdi32.lib delayimp.lib /DELAYLOAD:ViceHook.dll >nul || exit /b 1
build\bindtest.exe
