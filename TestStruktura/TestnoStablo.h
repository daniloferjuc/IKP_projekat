#pragma once

#include <stdint.h>

#include "../Cvor/ServerCvora.h"
#include "Konfiguracija.h"

/*
 * Stablo cvorova za testove celog sistema. Svi cvorovi rade u procesu testa, ali medjusobno
 * razgovaraju preko TCP-a, isto kao kada je svaki u svom procesu.
 */

/*
 * Prelazi na nove portove. Poziva se na pocetku svakog testa, jer sistem posle gasenja moze jos
 * neko vreme da drzi stare. TestnoStablo to radi samo.
 */
void UzmiNovePortove();

/* Vraca port za test koji je u toku. Pomeraj 0 koristi koren, a do 9 ostali cvorovi. */
uint16_t Port(int pomeraj);

/* Dodaje cvor na lokalnoj adresi u konfiguraciju. */
void DodajCvor(Konfiguracija* konfiguracija, uint32_t id, uint32_t roditeljId, uint16_t port,
               uint32_t potrosnja);

/* Mesta servera u stablu. Deca su pre roditelja, da ih svaki pri povezivanju odmah nadje. */
enum MestoServera {
    POTROSACI_10_11,
    POTROSACI_12_13,
    REGION_1,
    PODREGION,
    REGION_2,
    KOREN,
    BROJ_SERVERA
};

/* Celo stablo sa dijagrama 1 iz dizajna, sa ukupnom potrosnjom 520 W. */
class TestnoStablo {
public:
    /* Pravi sve servere, ali ih jos ne pokrece. */
    TestnoStablo(uint32_t cekanjeListaMs, uint32_t rezervaMs,
                 const PodesavanjaCvora& podesavanja);

    /* Gasi servere od korena nanize. */
    ~TestnoStablo();

    TestnoStablo(const TestnoStablo&) = delete;
    TestnoStablo& operator=(const TestnoStablo&) = delete;

    void Pokreni();

    /* Gasi jedan server i zatvara sve njegove veze. */
    void Ugasi(MestoServera mesto);

    ServerCvora* Server(MestoServera mesto);

    const Konfiguracija& Podaci() const;

private:
    Konfiguracija konfiguracija;
    HANDLE prekid;
    ServerCvora* serveri[BROJ_SERVERA];
};
