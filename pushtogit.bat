@echo off
setlocal EnableExtensions

rem ============================================================================
rem pushtogit.bat - Stage, commit, and push libdglib changes to GitHub
rem
rem Usage:
rem   pushtogit "Commit message describing your changes"
rem   pushtogit Commit message without quotes
rem   pushtogit                  (pushes already-committed local commits)
rem ============================================================================

cd /d "%~dp0"

rem Locate git executable (fallback to default Git for Windows install path)
set "GIT=git"
where git >nul 2>&1
if errorlevel 1 (
    if exist "C:\Program Files\Git\cmd\git.exe" (
        set "GIT=C:\Program Files\Git\cmd\git.exe"
    ) else (
        echo [ERROR] git not found in PATH or "C:\Program Files\Git\cmd\git.exe".
        exit /b 1
    )
)

rem Show help if requested
if /i "%~1"=="-h" goto :usage
if /i "%~1"=="--help" goto :usage
if "%~1"=="/?" goto :usage

rem Collect commit message (supports both quoted single arg and unquoted words)
set "MSG="
if not "%~1"=="" (
    if "%~2"=="" (
        set "MSG=%~1"
    ) else (
        set "MSG=%*"
    )
)

rem Check if working tree has any uncommitted or untracked changes
set "HAS_CHANGES="
for /f "delims=" %%L in ('"%GIT%" status --porcelain') do set "HAS_CHANGES=1"

if defined HAS_CHANGES (
    if not defined MSG (
        echo [ERROR] Uncommitted changes detected, but no commit message was provided.
        echo.
        "%GIT%" status -s
        echo.
        goto :usage
    )

    echo === Staging changes ===
    "%GIT%" status -s
    "%GIT%" add -A
    if errorlevel 1 (
        echo [ERROR] git add failed.
        exit /b 1
    )

    echo.
    echo === Committing: "%MSG%" ===
    "%GIT%" commit -m "%MSG%"
    if errorlevel 1 (
        echo [ERROR] git commit failed.
        exit /b 1
    )
) else (
    echo Working tree is clean - no new changes to commit.
)

echo.
echo === Pushing to remote ===
"%GIT%" push
if errorlevel 1 (
    echo [ERROR] git push failed.
    exit /b 1
)

echo.
echo === Done ===
"%GIT%" status -sb
exit /b 0

:usage
echo Usage: %~n0 "Commit message"
echo.
echo Examples:
echo   %~n0 "Added append to dg_log_set_to_file"
echo   %~n0 Fixed Doxyfile path stripping
echo   %~n0                  ^(push already-committed local commits^)
exit /b 1
