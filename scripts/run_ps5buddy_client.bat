@echo off
echo [PS5Buddy] Uruchamianie klienta glosowego (DualSense mic -^> Haru-4B -^> glosniki/sluchawki)...
echo [PS5Buddy] Uwaga: najpierw zamknij ewentualne poprzednie okno ps5buddy.exe (serwer obsluguje 1 rozmowe naraz).
echo.
"%~dp0..\build\Release\ps5buddy.exe" --mode remote --host 127.0.0.1 --port 8080 --lang en --speak-first --in-device DualSense --verbose %*
echo.
pause
