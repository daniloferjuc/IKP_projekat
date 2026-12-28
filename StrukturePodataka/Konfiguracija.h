#pragma once

#include <stdint.h>

#include "Stablo.h"
#include "Status.h"

/* Najvece dozvoljeno T i R, jedan sat. */
const uint32_t NAJVECE_VREME_MS = 3600000;

/* Podaci iz konfiguracionog fajla. Posle ucitavanja se samo citaju. */
struct Konfiguracija {
    uint32_t cekanjeListaMs = 0;    // T
    uint32_t rezervaMs = 0;         // R
    Stablo stablo;
};

/* Opis greske pri ucitavanju, za ispis korisniku. */
struct GreskaKonfiguracije {
    unsigned int linija;            // broj linije, ili 0 ako greska nije vezana za liniju
    uint32_t cvorId;                // ID cvora sa greskom, ili 0
    char opis[128];
};

/*
 * Ucitava konfiguraciju iz tekstualnog fajla i povezuje stablo.
 *
 * Svaka linija je jedno od sledeceg, sa razmacima ili tabovima izmedju podataka:
 *   # komentar
 *   T <ms>
 *   R <ms>
 *   cvor <id> <roditeljId> <naziv> <adresa> <port> <potrosnja>
 *
 * putanja        - putanja do fajla
 * konfiguracija  - prazna konfiguracija koja se popunjava
 * greska         - opis greske; moze biti NULL
 * Vraca:
 *   Ok
 *   NeispravanParametar  - pokazivac je NULL ili je konfiguracija vec ucitana
 *   NijePronadjeno       - fajl ne moze da se otvori
 *   NeispravanFormat     - linija nije ispravna, ili nedostaje T, R ili nijedan cvor
 *   VecPostoji, NeispravnaStruktura  - cvorovi ne cine ispravno stablo, ili dva cvora
 *                          imaju istu adresu i port, a nisu oba potrosaci
 *   NemaMemorije
 * Posle neuspeha konfiguracija je prazna i moze ponovo da se ucita.
 */
Status UcitajKonfiguraciju(const char* putanja, Konfiguracija* konfiguracija,
                           GreskaKonfiguracije* greska);

/*
 * Cita ceo broj bez znaka. Koristi se i za argumente programa.
 * Vraca false ako tekst nije ceo broj ili je broj veci od najveci.
 */
bool ProcitajBroj(const char* tekst, uint32_t najveci, uint32_t* broj);
