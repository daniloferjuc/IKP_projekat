#pragma once

#include <stddef.h>
#include <stdint.h>

#include "Status.h"

/*
 * Format poruka. Svaka poruka pocinje poljem duzina (uint32), koje sadrzi broj bajtova iza
 * njega, zatim ide tip (uint8), pa telo. Sva polja su u mreznom redosledu bajtova.
 *
 * Funkcije za upis prave celu poruku, zajedno sa poljem duzina. Funkcije za citanje dobijaju
 * sadrzaj bez tog polja, odnosno tip i telo, jer duzinu cita klasa Veza.
 */

const uint32_t VELICINA_POLJA_DUZINA = 4;
const uint32_t NAJVECA_DUZINA = 1024 * 1024;    // najveca vrednost polja duzina, 1 MiB
const uint32_t VELICINA_ZAHTEVA = 21;           // ceo zahtev na mrezi

enum class TipPoruke : uint8_t {
    Zahtev = 1,
    Odgovor = 2
};

enum class StatusOdgovora : uint8_t {
    Delimican = 0,
    Potpun = 1,
    NepoznatCilj = 2
};

struct Zahtev {
    uint64_t requestId;
    uint32_t ciljniId;              // deo za koji se racuna potrosnja
    uint32_t preostaloMs;           // Izvor salje 0, jer budzet odredjuje koren
};

/* Zbir jednog dela (unutrasnjeg cvora). */
struct DeoRezultata {
    uint32_t id;
    uint64_t zbir;
};

struct Odgovor {
    uint64_t requestId;
    uint32_t senderNodeId;          // uvek cvor koji salje poruku
    StatusOdgovora status;
    uint64_t ukupanZbir;            // u vatima
    uint32_t brojDelova;
    uint32_t brojNeodgovorenih;
    DeoRezultata* delovi;           // moze biti NULL ako je brojDelova 0
    uint32_t* neodgovoreni;         // ID-jevi; moze biti NULL ako je brojNeodgovorenih 0
};

/* Upisuje ceo zahtev u bafer velicine VELICINA_ZAHTEVA. */
void UpisiZahtev(const Zahtev& zahtev, uint8_t* bafer);

/* Vraca velicinu celog odgovora na mrezi u bajtovima, ili 0 ako je veci od dozvoljenog. */
uint32_t VelicinaOdgovora(const Odgovor& odgovor);

/*
 * Upisuje ceo odgovor u bafer.
 * velicinaBafera  - najmanje VelicinaOdgovora(odgovor)
 * Vraca Ok ili NeispravanParametar (bafer je mali, odgovor je prevelik ili nedostaje niz).
 */
Status UpisiOdgovor(const Odgovor& odgovor, uint8_t* bafer, uint32_t velicinaBafera);

/*
 * Cita tip primljene poruke.
 * Vraca Ok ili NeispravanFormat (poruka je prazna ili je tip nepoznat).
 */
Status ProcitajTip(const uint8_t* podaci, uint32_t duzina, TipPoruke* tip);

/*
 * Cita zahtev.
 * podaci, duzina  - tip i telo poruke
 * Vraca Ok ili NeispravanFormat.
 */
Status ProcitajZahtev(const uint8_t* podaci, uint32_t duzina, Zahtev* zahtev);

/*
 * Cita odgovor i zauzima memoriju za nizove delovi i neodgovoreni.
 * podaci, duzina  - tip i telo poruke
 * odgovor         - posle uspeha se oslobadja sa OslobodiOdgovor
 * Vraca Ok, NeispravanFormat ili NemaMemorije. Posle neuspeha nema sta da se oslobodi.
 */
Status ProcitajOdgovor(const uint8_t* podaci, uint32_t duzina, Odgovor* odgovor);

/* Oslobadja nizove koje je zauzeo ProcitajOdgovor. */
void OslobodiOdgovor(Odgovor* odgovor);
