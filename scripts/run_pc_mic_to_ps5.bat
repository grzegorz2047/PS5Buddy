@echo off
setlocal
set "PS5_IP=%~1"
if "%PS5_IP%"=="" set "PS5_IP=192.168.1.170"
echo [PS5Buddy] Przekazywanie mikrofonu PC/DualSense na zywo -^> PS5 (%PS5_IP%:24001)...
echo [PS5Buddy] Uruchom najpierw kafelek "PS5Buddy (Haru-4B)" na PS5 (2. strona launchera prospero-win).
echo [PS5Buddy] Klawisze: [m] programowe wyciszenie, [s] statystyki, [q] wyjscie.
echo [PS5Buddy] Przycisk Mute na padzie DualSense steruje bezposrednio sprzetowym mikrofonem i dioda LED.
echo.
"%~dp0..\build\Release\ps5buddy.exe" --mode forward --host %PS5_IP% --port 24001 --no-hid --verbose
pause
