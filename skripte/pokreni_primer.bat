@echo off
rem Pokrece sve cvorove iz konfiguracija\primer.txt, svaki u svom prozoru, i jedan Izvor.
rem Upotreba: pokreni_primer.bat [Debug ili Release] [opcije za potrosace C i D]
rem Primer:   pokreni_primer.bat Release -iskljucen 13
rem           pokreni_primer.bat Release -kasni 12 5000

setlocal
cd /d "%~dp0.."
set VERZIJA=%1
if "%VERZIJA%"=="" set VERZIJA=Release
set PROGRAMI=x64\%VERZIJA%
set KONFIGURACIJA=konfiguracija\primer.txt

if not exist "%PROGRAMI%\Cvor.exe" goto nema
if not exist "%PROGRAMI%\Izvor.exe" goto nema

start "Potrosaci A i B" "%PROGRAMI%\Cvor.exe" %KONFIGURACIJA% 10
start "Potrosaci C i D" "%PROGRAMI%\Cvor.exe" %KONFIGURACIJA% 12 %2 %3 %4 %5 %6 %7
start "Region 1" "%PROGRAMI%\Cvor.exe" %KONFIGURACIJA% 2
start "Podregion" "%PROGRAMI%\Cvor.exe" %KONFIGURACIJA% 4
start "Region 2" "%PROGRAMI%\Cvor.exe" %KONFIGURACIJA% 3
start "Drzava" "%PROGRAMI%\Cvor.exe" %KONFIGURACIJA% 1

rem Cvorovima treba malo vremena da se medjusobno povezu.
timeout /t 3 /nobreak >nul
start "Izvor" cmd /k "%PROGRAMI%\Izvor.exe" %KONFIGURACIJA%
exit /b 0

:nema
echo Nije pronadjen %PROGRAMI%\Cvor.exe ili Izvor.exe. Prvo uraditi Build Solution (%VERZIJA%).
pause
exit /b 1
