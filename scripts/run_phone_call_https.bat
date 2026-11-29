@echo off
setlocal
set "PS5_IP=%~1"
if "%PS5_IP%"=="" set "PS5_IP=192.168.1.170"
echo [PS5Buddy] Uruchamianie bramki HTTPS/WSS dla przegladarki w telefonie...
echo [PS5Buddy] Cel na PS5: %PS5_IP%:8765
echo.
python "%~dp0phone_https_proxy.py" --ps5-host %PS5_IP% --ps5-port 8765 --listen-port 8443
pause
