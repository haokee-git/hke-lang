@echo off
REM dist.bat — Build HKE Lang and assemble the distributable hke-lang\ folder.
REM
REM Usage:
REM   scripts\dist.bat            (full build + extension)
REM   scripts\dist.bat --no-ext   (skip VS Code extension packaging)
REM ─────────────────────────────────────────────────────────────────────────────

setlocal enabledelayedexpansion

set "ROOT=%~dp0.."
set "BUILD_DIR=%ROOT%\build"
set "DIST_DIR=%ROOT%\hke-lang"
set "EXT_DIR=%ROOT%\extension"
set "SKIP_EXT=0"

if "%1"=="--no-ext" set "SKIP_EXT=1"

REM ── 1. Configure ─────────────────────────────────────────────────────────────
echo [1/4] Configuring cmake...
if not exist "%BUILD_DIR%\CMakeCache.txt" (
    cmake -S "%ROOT%" -B "%BUILD_DIR%" -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
    if errorlevel 1 goto :error
) else (
    echo      already configured, skipping.
)

REM ── 2. Build ─────────────────────────────────────────────────────────────────
echo [2/4] Building hke and hlsp...
cmake --build "%BUILD_DIR%" --target hke hlsp
if errorlevel 1 goto :error

REM ── 3. VS Code extension ──────────────────────────────────────────────────────
if "%SKIP_EXT%"=="0" (
    echo [3/4] Packaging VS Code extension...
    pushd "%EXT_DIR%"
    if exist package-lock.json (
        npm ci --quiet 2>nul || npm install --quiet
    ) else (
        npm install --quiet
    )
    npm run compile
    npx --no-install vsce package
    if errorlevel 1 ( popd & goto :error )
    popd
) else (
    echo [3/4] Skipping VS Code extension.
)

REM ── 4. Assemble dist folder ───────────────────────────────────────────────────
echo [4/4] Assembling %DIST_DIR%...
if exist "%DIST_DIR%" rmdir /s /q "%DIST_DIR%"
mkdir "%DIST_DIR%"

copy /y "%BUILD_DIR%\bin\hke.exe"  "%DIST_DIR%\hke.exe"  >nul
copy /y "%BUILD_DIR%\bin\hlsp.exe" "%DIST_DIR%\hlsp.exe" >nul
echo      copied hke.exe, hlsp.exe

xcopy /e /i /q "%ROOT%\lib" "%DIST_DIR%\lib" >nul
echo      copied lib\

if "%SKIP_EXT%"=="0" (
    for %%f in ("%EXT_DIR%\hke-lang-*.vsix") do (
        copy /y "%%f" "%DIST_DIR%\" >nul
        echo      copied %%~nxf
    )
)

echo.
echo Distribution ready: %DIST_DIR%
echo.
goto :eof

:error
echo.
echo ERROR: Build failed. See output above.
exit /b 1
