@echo off
REM ============================================================
REM NoteBook - Build (Ninja)
REM ============================================================
call D:\myVScode\community\VC\Auxiliary\Build\vcvarsall.bat amd64

set "VS_CMAKE=D:\myVScode\community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
set "VS_NINJA=D:\myVScode\community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
set "PATH=%VS_NINJA%;%PATH%"

"%VS_CMAKE%" --build build

echo.
echo ============================================================
echo  BUILD DONE - exe: build\NoteBook.exe
echo ============================================================
