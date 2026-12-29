@echo off
rem Proverava curenje memorije i handle-ova alatom UMDH. Rezultati su u folderu rezultati.
rem Pokrenuti kao administrator: desni klik, pa Run as administrator.
rem Upotreba: pokreni_proveru_curenja.bat [opcije skripte provera_curenja.ps1]

powershell -NoProfile -ExecutionPolicy Bypass -Command "& '%~dp0provera_curenja.ps1' %*; exit $LASTEXITCODE"
pause
