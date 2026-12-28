#pragma once

#include <stdint.h>

#include "Konfiguracija.h"

/*
 * Racunanje rokova iz dizajna. T je vreme cekanja potrosaca, R je rezerva po nivou, a h broj
 * nivoa od cvora do najdubljeg potrosaca kome zahtev ide.
 */

/* Vremena za jedno dete, u milisekundama. */
struct VremeDeteta {
    uint32_t saljeSe;   // preostalo vreme u zahtevu; 0 znaci da se dete ne pita
    uint32_t cekaSe;    // koliko roditelj ceka odgovor, od trenutka slanja
};

/*
 * Vraca h za zahtev koji prolazi kroz cvor.
 * cilj  - trazeni deo; ispod je cvora, jednak mu je ili je iznad njega
 */
unsigned int NivoaZaZahtev(const CvorStabla* cvor, const CvorStabla* cilj);

/* Vraca ukupan budzet zahteva koji krece od korena: T + h * R. */
uint32_t PocetniBudzet(const Konfiguracija& konfiguracija, const CvorStabla* koren,
                       const CvorStabla* cilj);

/*
 * Racuna vremena za dete:
 *   potrosac  - salje se min(T, preostalo) i toliko se ceka
 *   medjucvor - salje se v = min(preostalo - R, T + h * R), a ceka se v + R
 * cilj         - trazeni deo, isto kao kod NivoaZaZahtev
 * preostaloMs  - vreme do roka samog roditelja
 */
VremeDeteta IzracunajVremeDeteta(const Konfiguracija& konfiguracija, const CvorStabla* dete,
                                 const CvorStabla* cilj, uint32_t preostaloMs);
