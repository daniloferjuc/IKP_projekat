# Propagator – agregator potrošnje

Projekat 21 iz predmeta Industrijski komunikacioni protokoli (2026/27), Tim 21.

Distribuirani servis za proračun potrošnje električne energije. Čvorovi čine stablo: koren je država, unutrašnji čvorovi su delovi države, a listovi su potrošači. Zahtev se spušta od korena ka potrošačima, a odgovori se vraćaju nagore i sabiraju u svakom čvoru. Ako neki potrošač ne odgovori za T milisekundi, rezultat je delimičan i sadrži spisak potrošača koji nedostaju.

Napisan je u jeziku C++ za Windows (WinSock2), sa sopstvenim strukturama podataka, bez STL-a.

## Projekti u rešenju

| Projekat | Vrsta | Sadržaj |
|---|---|---|
| `StrukturePodataka` | statička biblioteka | kružni bafer, hash mapa, stablo, učitavanje konfiguracije |
| `Mreza` | statička biblioteka | soketi, veze sa baferima, format poruka |
| `Cvor` | konzolna aplikacija | koren, međučvor ili proces sa potrošačima |
| `Izvor` | konzolna aplikacija | klijent koji šalje zahteve i ispisuje rezultate |
| `TestStruktura` | konzolna aplikacija | testovi struktura podataka, mreže i celog sistema |

## Prevođenje

Potreban je Visual Studio 2022 sa komponentom *Desktop development with C++*.

1. Otvoriti `IKP_Projekat21.sln`.
2. Izabrati `Debug` ili `Release` i platformu `x64`.
3. Pokrenuti **Build → Build Solution**.

Programi se nalaze u folderu `x64\Debug` ili `x64\Release`.

## Pokretanje primera

Komande se pokreću iz glavnog foldera projekta. Skripta pokreće svih 6 čvorova iz fajla `konfiguracija\primer.txt` i jedan Izvor, svaki u svom prozoru:

```bat
skripte\pokreni_primer.bat Release
```

U prozoru Izvora se unosi ID dela, a ENTER bez broja traži celu državu. Očekivani ukupan rezultat je 520 W.

Delimičan rezultat se dobija kada je neki od potrošača C (12) i D (13) isključen ili sporiji od roka T:

```bat
skripte\pokreni_primer.bat Release -iskljucen 13
skripte\pokreni_primer.bat Release -kasni 12 5000
```

Čvor se gasi tasterom ENTER ili kombinacijom Ctrl+C.

### Pojedinačno pokretanje

```bat
x64\Release\Cvor.exe <konfiguracija> <id> [opcije]
x64\Release\Izvor.exe <konfiguracija> [<id>] [<broj zahteva>] [<najvise u toku>]
```

| Opcija programa `Cvor.exe` | Značenje |
|---|---|
| `-kasni <id> <ms>` | potrošač odgovara tek posle zadatog vremena |
| `-iskljucen <id>` | potrošač ne odgovara |
| `-radnika <broj>` | broj radnih niti, od 1 do 32 (podrazumevano 8) |
| `-cekaj <ms>` | najduže čekanje na povezivanje sa decom (podrazumevano 30.000) |
| `-dogadjaj <naziv>` | imenovani događaj koji gasi čvor; koriste ga skripte |

Ako je broj zahteva zadat, a ID je 0, Izvor redom traži sve delove stabla.

## Konfiguracija

Tekstualni fajl, isti za sve procese:

```
T 2000
R 200
#    id  roditeljId  naziv       adresa     port  potrosnja (W)
cvor 1   0           Drzava      127.0.0.1  5000  0
cvor 2   1           Region_1    127.0.0.1  5001  0
cvor 10  2           Potrosac_A  127.0.0.1  5101  150
```

`T` je vreme čekanja potrošača, a `R` rezerva po nivou stabla, oba u milisekundama. Potrošači sa istom adresom i portom rade u istom procesu.

## Testovi

| Provera | Pokretanje |
|---|---|
| Testovi ispravnosti (66) | `x64\Debug\TestStruktura.exe` |
| Stress testovi | `skripte\pokreni_stress.bat` |
| Stress test sa profilerom | `skripte\pokreni_stress.bat -Profil` |
| Curenje memorije i handle-ova (UMDH) | `skripte\pokreni_proveru_curenja.bat` |

Skripte koriste `Release` verziju, a rezultate upisuju u folder `rezultati`. Uslovi su opisani na početku svake skripte:

- za profiler je potreban Visual Studio, a skripta se pokreće iz PowerShell-a otvorenog kao administrator. Pre toga treba isključiti praćenje memorije (UST) za `Cvor.exe`, ako je ostalo uključeno, jer utiče na merenje: `gflags /i Cvor.exe -ust`;
- provera curenja se pokreće kao administrator i koristi alate UMDH i GFlags iz SDK-a za Windows 10, jer UMDH iz SDK-a za Windows 11 ima [poznatu grešku](https://learn.microsoft.com/en-us/troubleshoot/windows/win32/umdh-windows-11-sdk-not-work-fine). Folder sa alatima se zadaje opcijom `-Alati`.

## Dokumentacija

- [Projektna dokumentacija](dokumentacija/IKP_Tim21_dokumentacija.docx)
- [Dizajn sistema](dokumentacija/IKP_Tim21_dizajnV3.docx)
- [Rezultati stress testova](dokumentacija/stress-testovi/Rezultati.md)
- [Provera curenja memorije i handle-ova](dokumentacija/curenje-memorije/Rezultati.md)
- [Rezultati profilera](dokumentacija/profiler/Rezultati.md)
