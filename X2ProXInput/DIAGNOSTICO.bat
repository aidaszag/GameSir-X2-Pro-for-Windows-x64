@echo off
rem Si el servicio esta instalado hace falta ser administrador para pararlo un momento.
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
title X2ProXInput - Diagnostico
X2ProXInput.exe --diagnostico --sin-pausa
echo.
pause
