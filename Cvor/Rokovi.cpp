#include "Rokovi.h"

static uint32_t Manji(uint32_t a, uint32_t b) {
    return a < b ? a : b;
}

/* T + h * R. Ucitavanje konfiguracije je proverilo da to staje u 32 bita i za koren. */
static uint32_t VremeZaNivoe(const Konfiguracija& konfiguracija, unsigned int nivoa) {
    return konfiguracija.cekanjeListaMs + nivoa * konfiguracija.rezervaMs;
}

unsigned int NivoaZaZahtev(const CvorStabla* cvor, const CvorStabla* cilj) {
    if (cilj->dubina > cvor->dubina) {
        return cilj->dubina - cvor->dubina + cilj->visina;
    }
    return cvor->visina;
}

uint32_t PocetniBudzet(const Konfiguracija& konfiguracija, const CvorStabla* koren,
                       const CvorStabla* cilj) {
    return VremeZaNivoe(konfiguracija, NivoaZaZahtev(koren, cilj));
}

VremeDeteta IzracunajVremeDeteta(const Konfiguracija& konfiguracija, const CvorStabla* dete,
                                 const CvorStabla* cilj, uint32_t preostaloMs) {
    VremeDeteta vreme = { 0, 0 };
    if (dete->brojDece == 0) {
        vreme.saljeSe = Manji(konfiguracija.cekanjeListaMs, preostaloMs);
        vreme.cekaSe = vreme.saljeSe;
    } else if (preostaloMs > konfiguracija.rezervaMs) {
        vreme.saljeSe = Manji(preostaloMs - konfiguracija.rezervaMs,
                              VremeZaNivoe(konfiguracija, NivoaZaZahtev(dete, cilj)));
        vreme.cekaSe = vreme.saljeSe + konfiguracija.rezervaMs;
    }
    return vreme;
}
