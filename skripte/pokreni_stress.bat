@echo off
rem Pokrece stress testove i upisuje rezultate u folder rezultati.
rem Upotreba: pokreni_stress.bat [opcije skripte stress_test.ps1]
rem Primer:   pokreni_stress.bat
rem           pokreni_stress.bat -Potrosaca 50,500 -Zahteva 5000
rem           pokreni_stress.bat -Profil

powershell -NoProfile -ExecutionPolicy Bypass -Command "& '%~dp0stress_test.ps1' %*; exit $LASTEXITCODE"
pause
