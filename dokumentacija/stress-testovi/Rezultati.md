# Rezultati stress testova

Merenja su izvršena 29.12.2026. skriptom `skripte/pokreni_stress.bat`, u Release verziji, na računaru sa Windows-om i 16 logičkih procesora. Svi procesi rade na istom računaru i komuniciraju preko TCP-a na lokalnoj adresi. Svi podaci su u fajlu [rezime.csv](rezime.csv).

## Topologija i podešavanja

Stablo ima 4 nivoa i u svim merenjima je isto, a menja se samo broj potrošača:

| Nivo | Dubina | Broj čvorova |
|---|---|---|
| koren (država) | 0 | 1 |
| regioni | 1 | 2, svaki sa po 5 podregiona |
| podregioni | 2 | 10 |
| potrošači | 3 | 10, 100 ili 1000, ravnomerno po podregionima |

- Svaki od 13 unutrašnjih čvorova je poseban proces. Potrošači jednog regiona rade u istom procesu, pa ukupno radi 15 procesa `Cvor.exe` i jedan `Izvor.exe`.
- Rok za čekanje potrošača je T = 2000 ms, a rezerva po nivou R = 200 ms.
- Svaki čvor ima 8 radnih niti.

## Testovi

1. **Celo stablo.** Šalje se 50.000, 5.000 i 500 zahteva za 10, 100 i 1000 potrošača, pa svako merenje ima ukupno 500.000 odgovora potrošača. Radi se sa jednim zahtevom u toku, da se vidi samo kašnjenje kroz stablo, i sa najviše 10 zahteva u toku.
2. **Različiti delovi.** 10.000 zahteva redom traži svih 13 delova stabla sa 1000 potrošača, uz najviše 10 zahteva u toku.
3. **Spori potrošači.** 200 zahteva za celo stablo sa 1000 potrošača, od kojih 100 odgovara tek posle 3000 ms, dakle posle roka T. U toku je najviše 10 zahteva.

Izvor za svaki odgovor proverava ukupan zbir i zbir svakog dela, jer je potrošnja svih potrošača poznata iz konfiguracije. U testu 3 proverava i da spisak neodgovorenih sadrži tačno 100 sporih potrošača.

## Vreme odziva i protok

p95 je vreme od kog nije duže 95% zahteva.

| Test | Potrošača | U toku | Zahteva | Prosek (ms) | p95 (ms) | Maksimum (ms) | Zahteva u sekundi |
|---|---:|---:|---:|---:|---:|---:|---:|
| 1 | 10 | 1 | 50.000 | 0,33 | 0,39 | 1,03 | 2926 |
| 1 | 10 | 10 | 50.000 | 1,47 | 1,94 | 13,35 | 6693 |
| 1 | 100 | 1 | 5.000 | 1,22 | 1,46 | 16,16 | 810 |
| 1 | 100 | 10 | 5.000 | 8,35 | 9,30 | 28,27 | 1193 |
| 1 | 1000 | 1 | 500 | 9,06 | 9,94 | 22,41 | 110 |
| 1 | 1000 | 10 | 500 | 89,02 | 102,09 | 123,50 | 112 |
| 2 | 1000 | 10 | 10.000 | 20,08 | 40,62 | 54,26 | 497 |
| 3 | 1000 (100 sporih) | 10 | 200 | 2006,66 | 2017,93 | 2028,76 | 5 |

![p95 vremena odziva](odziv.png)

![Broj odgovora potrošača u sekundi](protok.png)

## Resursi

Vrednosti su zbir za svih 15 procesa `Cvor.exe`. Procesor je prosek tokom merenja, kao procenat svih 16 logičkih procesora. Memorija i broj niti su najveće vrednosti, uzorkovane svakih pola sekunde. Mreža je zbir bajtova poruka koje su poslali čvorovi i Izvor, bez TCP/IP zaglavlja.

| Test | Potrošača | U toku | Procesor (%) | Radna memorija (MB) | Privatna memorija (MB) | Mreža (MB) | Mreža (MB/s) | Niti | Promena konteksta u sekundi |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 10 | 1 | 30,3 | 71,8 | 18,5 | 80,35 | 4,67 | 236 | 192.591 |
| 1 | 10 | 10 | 86,6 | 72,5 | 19,1 | 80,35 | 10,56 | 234 | 619.616 |
| 1 | 100 | 1 | 40,9 | 72,0 | 18,7 | 31,64 | 5,03 | 236 | 257.141 |
| 1 | 100 | 10 | 65,6 | 72,6 | 19,2 | 31,64 | 7,32 | 236 | 387.595 |
| 1 | 1000 | 1 | 43,9 | 76,1 | 22,3 | 26,77 | 5,74 | 236 | 293.000 |
| 1 | 1000 | 10 | 43,2 | 76,4 | 22,7 | 26,77 | 5,82 | 236 | 271.967 |
| 2 | 1000 | 10 | 41,2 | 76,2 | 22,5 | 124,28 | 6,14 | 236 | 284.632 |
| 3 | 1000 (100 sporih) | 10 | 3,2 | 76,5 | 22,8 | 10,94 | 0,27 | 236 | 17.776 |

## Zapažanja

- **Ispravnost.** Na sve zahteve je stigao odgovor. U testovima 1 i 2 svi odgovori su potpuni. Nije bilo nijednog pogrešnog zbira, a svi čvorovi su se posle svakog merenja uredno ugasili.
- **Rast stabla.** Sa jednim zahtevom u toku, 100 puta više potrošača povećava prosečan odziv oko 27 puta (sa 0,33 na 9,06 ms). To je i dalje mnogo manje od roka T.
- **Više zahteva u toku.** Za 10 potrošača protok raste oko 2,3 puta, a za 100 oko 1,5 puta. Za 1000 potrošača ostaje isti (110 i 112 zahteva u sekundi), a odziv je oko 10 puta duži. Zahtevi tada uglavnom čekaju u redovima: oba procesa sa potrošačima su pri gašenju ispisala da je njihov red zahteva dostigao kapacitet od 1024 (`Primljeno zahteva: 250000 (najvise u redu: 1024)`).
- **Granica obrade.** Sa 100 i 1000 potrošača sistem obrađuje najviše oko 110–120 hiljada odgovora potrošača u sekundi, iako procesor nije potpuno zauzet. Profilerom su identifikovana glavna mesta utroška vremena procesora, opisana u [rezultatima profilera](../profiler/Rezultati.md).
- **Spori potrošači.** Svih 200 odgovora je delimično, a spisak neodgovorenih je uvek tačan. Odziv je približno T, pa spori potrošači ne zadržavaju odgovor duže od roka. Najkraći odziv (1985 ms) je malo ispod T, jer čvorovi rok mere sistemskim satom koji se pomera u koracima do 16 ms. Svih 20.000 zakasnelih odgovora je stiglo i ignorisano.
- **Resursi.** Broj niti ne zavisi od broja potrošača ni zahteva, jer čvorovi koriste fiksan broj radnih niti. Memorija između najmanjeg i najvećeg stabla raste za oko 5 MB.
