@echo off
setlocal
set "SCRIPT_DIR=%~dp0"
set "GAME_DIR=%SCRIPT_DIR%"
if exist "%SCRIPT_DIR%tools\roster_studio\desktop_app.py" (
    set "APP_PY=%SCRIPT_DIR%tools\roster_studio\desktop_app.py"
) else if exist "%SCRIPT_DIR%desktop_app.py" (
    set "APP_PY=%SCRIPT_DIR%desktop_app.py"
    set "GAME_DIR=%SCRIPT_DIR%..\.."
) else (
    echo Could not locate Custom Story Creator desktop_app.py.
    pause
    exit /b 1
)
where pythonw >nul 2>&1
if %ERRORLEVEL%==0 (
    start "" pythonw "%APP_PY%" --game-dir "%GAME_DIR%"
) else (
    python "%APP_PY%" --game-dir "%GAME_DIR%"
)
