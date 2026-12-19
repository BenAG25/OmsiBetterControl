@echo off
setlocal
set "OMSI="
for /f "tokens=2,*" %%a in ('reg query "HKLM\SOFTWARE\WOW6432Node\aerosoft\OMSI 2" /v Product_Path 2^>nul ^| find "Product_Path"') do set "OMSI=%%b"
if not exist "%OMSI%\Omsi.exe" set /p "OMSI=OMSI-2-Ordner eingeben: "
for %%e in (dll opl ini log) do if exist "%OMSI%\plugins\OmsiBetterControl.%%e" del "%OMSI%\plugins\OmsiBetterControl.%%e"
echo Entfernt.
pause
