@echo off
rem Instala X2ProXInput como servicio de Windows (arranca solo con el PC).
net session >nul 2>&1
if not errorlevel 1 goto admin
echo Pidiendo permiso de administrador a Windows...
powershell -NoProfile -ExecutionPolicy Bypass -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
if errorlevel 1 echo. & echo No se ha concedido el permiso. & pause
exit /b
:admin
cd /d "%~dp0"
title X2ProXInput - Instalar servicio
X2ProXInput.exe --instalar --sin-pausa
echo.
pause
