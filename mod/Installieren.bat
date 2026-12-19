@echo off
setlocal
set "OMSI="
for /f "tokens=2,*" %%a in ('reg query "HKLM\SOFTWARE\WOW6432Node\aerosoft\OMSI 2" /v Product_Path 2^>nul ^| find "Product_Path"') do set "OMSI=%%b"
if not exist "%OMSI%\Omsi.exe" set /p "OMSI=OMSI-2-Ordner eingeben: "
if not exist "%OMSI%\Omsi.exe" echo Omsi.exe nicht gefunden. & pause & exit /b 1
copy /y "%~dp0plugins\OmsiBetterControl.dll" "%OMSI%\plugins\" || (echo Bitte OMSI beenden und nochmal versuchen. & pause & exit /b 1)
copy /y "%~dp0plugins\OmsiBetterControl.opl" "%OMSI%\plugins\" || (pause & exit /b 1)
if not exist "%OMSI%\plugins\OmsiBetterControl.ini" copy "%~dp0plugins\OmsiBetterControl.ini" "%OMSI%\plugins\"
echo Installiert in "%OMSI%\plugins". Eigene Einstellungen bleiben erhalten.
pause
