# Rezultati profilera

Cilj je da se ispita zapažanje iz [stress testova](../stress-testovi/Rezultati.md): sistem obrađuje najviše oko 110–120 hiljada odgovora potrošača u sekundi, iako procesor nije potpuno zauzet.

## Postupak

Merenja su izvršena 29.12.2026. komandom `skripte/pokreni_stress.bat -Profil`, u Release verziji, na istom računaru kao i stress testovi (16 logičkih procesora). Stablo je isto kao u testu 1 sa 1000 potrošača, uz 2000 zahteva i najviše 10 u toku. Merenje se ponavlja tri puta, a alat CPU Usage iz Visual Studija svaki put prati drugi proces: koren, jedan podregion i jedan od dva procesa sa potrošačima. Nazivi Windows funkcija su određeni iz Microsoft-ovih simbola.

## Zauzeće po procesu

| Proces | Vreme procesora (ms) | Trajanje (s) | Zauzeto jezgara | Najviše zahteva u redu |
|---|---:|---:|---:|---:|
| Koren | 485 | 29,02 | 0,02 | 9 |
| Podregion | 7.453 | 18,91 | 0,39 | 3 |
| Potrošači | 28.416 | 18,91 | 1,50 | 1024 (pun red) |

Merenje korena je trajalo duže od ostala dva (69 umesto 106 zahteva u sekundi), pa se vremena trajanja između njih ne porede. Koren je i tada koristio samo oko 2% jednog jezgra.

## Na šta se troši vreme

Procenat ukupnog vremena procesora posmatranog procesa, bez vremena u pozvanim funkcijama:

| Funkcije | Koren | Podregion | Potrošači |
|---|---:|---:|---:|
| `send` | 39,4 | 67,8 | 66,5 |
| `EnterCriticalSection`, `LeaveCriticalSection` | 5,2 | 8,8 | 22,8 |
| `select` | 20,4 | 10,5 | 0,2 |
| `recv` | 8,2 | 6,3 | 1,6 |
| čekanje i signaliziranje reda (`WaitForMultipleObjects`, `ReleaseSemaphore`) | 4,1 | 0,1 | 3,2 |
| `malloc`, `calloc`, `free` | 3,3 | – | 1,5 |

Crtica znači da funkcije nisu među prvih 19 po utrošku.

CPU Usage meri samo vreme koje niti provedu na procesoru. Zato red o kritičnim sekcijama pokazuje koliko procesora troši ulazak i izlazak iz njih, a ne koliko su niti blokirane dok čekaju.

Put kojim proces sa potrošačima troši najviše vremena:

![Putanja sa najvećim utroškom u procesu sa potrošačima](potrosaci.png)

Adresa u poslednjem redu je u funkciji `send`, za koju Visual Studio nije učitao naziv.

## Zaključak

Profil i popunjenost redova ukazuju na procese sa potrošačima kao glavno mesto za dalju optimizaciju:

- **Popunjenost redova.** Samo se kod procesa sa potrošačima red zahteva puni do kraja, a oni troše i najviše procesora.
- **Slanje.** U posmatranom procesu slanje čini oko 66,5% vremena procesora. Proces je obradio 1.000.000 odgovora i na slanje potrošio 18,9 s, što je u proseku oko 19 mikrosekundi vremena procesora po odgovoru. To nije izmereno trajanje jednog poziva `send`.
- **Sinhronizacija.** Ulazak u kritične sekcije i izlazak iz njih čine oko 22,8% vremena procesora.

Odgovor svakog potrošača je posebna poruka, koju čvor odmah pokušava da pošalje, a u izlazni bafer stavlja samo ono što soket ne primi. Slanje preko iste veze je zaključano, da se poruke ne bi pomešale. Proces sa potrošačima ima pet takvih veza, po jednu sa svakim podregionom, i svaka se zaključava posebno.

**Moguće unapređenje** je grupno slanje: odgovori za istu vezu bi se skupljali u jedan bafer i slali zajedno, što bi moglo da smanji broj poziva i zaključavanja. Korist i uticaj na protok trebalo bi potvrditi uporednim merenjem.
