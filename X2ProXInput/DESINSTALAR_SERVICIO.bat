@echo off
rem Quita el servicio X2ProXInput y sus archivos de Archivos de programa.
net session >nul 2>&1
if not errorlevel 1 goto admin
echo Pidiendo permiso de administrador a Windows...
powershell -NoProfile -ExecutionPolicy Bypass -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
if errorlevel 1 echo. & echo No se ha concedido el permiso. & pause
exit /b
:admin
cd /d "%~dp0"
title X2ProXInput - Desinstalar servicio
X2ProXInput.exe --desinstalar --sin-pausa
echo.
pause
