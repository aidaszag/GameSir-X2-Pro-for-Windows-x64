@echo off
sc query X2ProXInput >nul 2>&1
if errorlevel 1 goto run
net session >nul 2>&1
if not errorlevel 1 goto admin
echo Pidiendo permiso de administrador a Windows...
powershell -NoProfile -ExecutionPolicy Bypass -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
if errorlevel 1 echo. & echo No se ha concedido el permiso. & pause
exit /b
:admin
:run
cd /d "%~dp0"
if exist X2ProXInput.ini (del X2ProXInput.ini & echo Calibracion borrada: se usara el mapeo por defecto.) else (echo No habia calibracion guardada en esta carpeta.)
if exist "%ProgramFiles%\X2ProXInput\X2ProXInput.ini" (del "%ProgramFiles%\X2ProXInput\X2ProXInput.ini" & echo Calibracion del servicio borrada: el servicio usa ya el mapeo por defecto.)
echo.
pause
