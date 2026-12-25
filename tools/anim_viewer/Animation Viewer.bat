@echo off
setlocal
set "SCRIPT_DIR=%~dp0"
set "APP_PY=%SCRIPT_DIR%app.py"
if not exist "%APP_PY%" (
    set "APP_PY=%SCRIPT_DIR%tools\anim_viewer\app.py"
)
if not exist "%APP_PY%" (
    echo Could not locate Animation Viewer app.py.
    pause
    exit /b 1
)
where pythonw >nul 2>&1
if %ERRORLEVEL%==0 (
    start "" pythonw "%APP_PY%" --game-dir "%SCRIPT_DIR%"
) else (
    python "%APP_PY%" --game-dir "%SCRIPT_DIR%"
)
