# Provera curenja memorije i handle-ova

Provera je izvršena 29.12.2026. skriptom `skripte/pokreni_proveru_curenja.bat`, u Release verziji. **U sprovedenoj proveri ni kod jednog od 6 procesa nije uočeno curenje memorije ni handle-ova.**

## Postupak

- Radi se na stablu iz `konfiguracija/primer.txt`: koren, dva regiona, podregion i dva procesa sa po dva potrošača, ukupno 6 procesa `Cvor.exe`. Rokovi su skraćeni na T = 200 ms i R = 100 ms.
- Potrošač 13 je isključen, pa se proverava i put kojim prolaze zahtevi sa isteklim rokom i delimičnim odgovorom.
- Prvo ide zagrevanje od 10.000 zahteva, pa snimak 1. Zatim se dva puta ponavlja isto opterećenje od 20.000 zahteva, a posle svakog se pravi novi snimak. Svakih 1.000 zahteva ide preko nove veze sa korenom, pa se proverava i oslobađanje zatvorenih veza.
- Snimke pravi alat UMDH. Snimak sadrži svaki zauzet blok na heap-u i niz funkcija koje su ga zauzele. Opterećenja su ista, pa bi mesto koje curi poraslo u oba poređenja.
- Uz svaki snimak se beleže broj handle-ova i privatna memorija procesa.

UMDH iz SDK-a za Windows 11 ima [poznatu grešku](https://learn.microsoft.com/en-us/troubleshoot/windows/win32/umdh-windows-11-sdk-not-work-fine) i ne vidi mesta zauzimanja memorije, pa je korišćen UMDH iz SDK-a za Windows 10 (10.0.19041).

## Rezultati

Handle-ovi i privatna memorija su vrednosti u snimcima 1, 2 i 3.

| Proces | Razlika 1–2 (B) | Razlika 2–3 (B) | Handle-ova | Privatna memorija (KB) |
|---|---:|---:|---:|---:|
| Država (1) | −2632 | 0 | 124 / 124 / 124 | 1832 / 1752 / 1760 |
| Region 1 (2) | −3144 | 0 | 124 / 124 / 124 | 1748 / 1672 / 1672 |
| Region 2 (3) | −3144 | 0 | 124 / 124 / 124 | 1812 / 1716 / 1724 |
| Podregion (4) | −3144 | 0 | 126 / 126 / 126 | 1792 / 1704 / 1704 |
| Potrošači A i B (10) | −3144 | 0 | 117 / 117 / 117 | 1592 / 1496 / 1496 |
| Potrošači C i D (12) | −3144 | 0 | 117 / 117 / 117 | 1596 / 1504 / 1504 |

UMDH poređenja su u folderu [umdh](umdh), na primer [1-razlika-2.txt](umdh/1-razlika-2.txt) je poređenje snimaka 2 i 3 za koren. Ista tabela je u fajlu [izvestaj.csv](izvestaj.csv).

## Zapažanja

- **Memorija.** Između snimaka 2 i 3 nijedno mesto u programu nije ni poraslo ni palo, iako je obrađeno 20.000 zahteva. Stanje svakog zahteva i svaki primljen odgovor se dakle oslobode.
- **Prva razlika.** Pad od 3144 B je memorija niti koje Windows sam napravi pri pokretanju programa i kasnije ugasi (`ntdll!TppWorkerThread`). Koren uz to ima i 512 B više koje je zauzeo WinSock pri prihvatanju veze (`WS2_32!accept`). Drugih 20 veza taj iznos nije povećalo.
- **Handle-ovi.** Broj je isti u sva tri snimka, pa su soketi zatvorenih veza oslobođeni.
- **Privatna memorija.** U snimcima 2 i 3 je manja nego u prvom, a između ta dva se menja najviše za 8 KB.
- **Gašenje.** Svih 6 procesa se posle provere uredno ugasilo, sa izlaznim kodom 0.
