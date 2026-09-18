@echo off
REM ============================================================
REM NoteBook - CMake configure (Ninja + VS cmake)
REM ============================================================
call D:\myVScode\community\VC\Auxiliary\Build\vcvarsall.bat amd64

set "VS_CMAKE=D:\myVScode\community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
set "VS_NINJA=D:\myVScode\community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
set "PATH=%VS_NINJA%;%PATH%"

if exist build rd /s /q build

"%VS_CMAKE%" -B build -G Ninja -DCMAKE_PREFIX_PATH=D:/myVScode/QT/5.14.2/msvc2017_64
