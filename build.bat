@echo off
setlocal
cd /d "%~dp0"
where cl >nul 2>&1 || call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist build mkdir build
set "FLAGS=/nologo /O2 /MT /std:c++20 /EHsc /W4 /DNOMINMAX /I sdk\inc"
cl %FLAGS% src\morephotos.cpp /Fo:build\morephotos.obj /link /DLL /OUT:build\MorePhotos.asi sdk\lib\ViceHook.lib || exit /b 1
if "%~1"=="" exit /b 0
set "V=%~1"
cl %FLAGS% /I "%V%\core\include" /c "%V%\core\src\save_blob.cpp" /Fo:build\blobs.obj || exit /b 1
cl %FLAGS% /I "%V%\core\include" /DTEST_GALLERY src\morephotos.cpp build\blobs.obj /Fo:build\test.obj /Fe:build\test.exe sdk\lib\ViceHook.lib || exit /b 1
build\test.exe