@echo off
setlocal
set "ROOT=%~dp0"
if exist "%ROOT%tools\mod_importer\app.py" (
    set "TOOLS=%ROOT%tools"
    set "GAME_DIR=%ROOT%"
) else (
    set "TOOLS=%ROOT%.."
    set "GAME_DIR=%ROOT%..\.."
)
set "PYTHONPATH=%TOOLS%;%PYTHONPATH%"
where pythonw >nul 2>&1
if %ERRORLEVEL%==0 (
    start "" pythonw -m mod_importer.app --game-dir "%GAME_DIR%"
) else (
    python -m mod_importer.app --game-dir "%GAME_DIR%"
)
