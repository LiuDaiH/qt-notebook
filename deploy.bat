@echo off
chcp 65001 >nul 2>&1
REM ============================================================
REM NoteBook - One-click Deploy Script
REM Usage: After rebuilding, run this to update the deploy folder
REM ============================================================

set "PROJECT_DIR=%~dp0"
set "DEPLOY_DIR=%PROJECT_DIR%deploy"
set "QT_BIN=D:\myVScode\QT\5.14.2\msvc2017_64\bin"
set "EXE_SRC=%PROJECT_DIR%build\Debug\NoteBook.exe"

echo.
echo ============================================================
echo  NoteBook Deploy Script
echo ============================================================
echo.

REM --- 1. Create deploy folder ---
if not exist "%DEPLOY_DIR%" mkdir "%DEPLOY_DIR%"

REM --- 2. Copy exe ---
if not exist "%EXE_SRC%" (
    echo [ERROR] NoteBook.exe not found at: %EXE_SRC%
    echo Please build the project first.
    pause
    exit /b 1
)
copy /Y "%EXE_SRC%" "%DEPLOY_DIR%\NoteBook.exe" >nul
echo [OK] exe copied

REM --- 3. Run windeployqt ---
echo [INFO] Running windeployqt...
set "PATH=%QT_BIN%;%PATH%"
"%QT_BIN%\windeployqt.exe" "%DEPLOY_DIR%\NoteBook.exe" --no-translations --no-system-d3d-compiler --no-opengl-sw 2>nul
echo [OK] Qt dependencies collected

REM --- 4. Copy runtime resources ---
if exist "%PROJECT_DIR%build\Debug\qss" (
    xcopy /Y /E /I "%PROJECT_DIR%build\Debug\qss" "%DEPLOY_DIR%\qss" >nul 2>&1
    echo [OK] qss copied
)
if exist "%PROJECT_DIR%build\Debug\resources" (
    xcopy /Y /E /I "%PROJECT_DIR%build\Debug\resources" "%DEPLOY_DIR%\resources" >nul 2>&1
    echo [OK] resources copied
)

REM --- 5. Database: NEVER overwrite user data ---
REM Only create an initial db if deploy has none.
if not exist "%DEPLOY_DIR%\notebook.db" (
    if exist "%PROJECT_DIR%build\Debug\notebook.db" (
        copy /Y "%PROJECT_DIR%build\Debug\notebook.db" "%DEPLOY_DIR%\notebook.db" >nul 2>&1
        echo [OK] initial notebook.db created
    )
)

REM --- 6. Copy OpenSSL DLLs (required for HTTPS / AI assistant) ---
if exist "%PROJECT_DIR%ssl\libssl-1_1-x64.dll" (
    copy /Y "%PROJECT_DIR%ssl\libssl-1_1-x64.dll" "%DEPLOY_DIR%" >nul 2>&1
    copy /Y "%PROJECT_DIR%ssl\libcrypto-1_1-x64.dll" "%DEPLOY_DIR%" >nul 2>&1
    echo [OK] OpenSSL DLLs copied
) else (
    echo [WARN] ssl folder missing - AI assistant HTTPS may fail!
)

echo.
echo ============================================================
echo  DEPLOY COMPLETE!
echo  Location: %DEPLOY_DIR%
echo  Double-click NoteBook.exe or use the desktop shortcut.
echo ============================================================
echo.
pause
