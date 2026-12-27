#include "HashMapa.h"

#include <stdlib.h>

static const unsigned int NAJMANJE_LANACA = 16;
static const unsigned int NAJVISE_LANACA = 1u << 30;

HashMapa::HashMapa()
    : lanci(NULL), brojLanaca(0), brojElemenata(0), napravljena(false), pristup() {
}

HashMapa::~HashMapa() {
    Unisti();
}

Status HashMapa::Napravi(unsigned int ocekivaniBroj) {
    if (napravljena || ocekivaniBroj > NAJVISE_LANACA / 4 * 3) {
        return Status::NeispravanParametar;
    }

    unsigned int potrebnoLanaca = NAJMANJE_LANACA;
    while (potrebnoLanaca / 4 * 3 < ocekivaniBroj) {
        potrebnoLanaca *= 2;
    }

    lanci = static_cast<Element**>(calloc(potrebnoLanaca, sizeof(Element*)));
    if (lanci == NULL) {
        return Status::NemaMemorije;
    }
    InitializeCriticalSection(&pristup);
    brojLanaca = potrebnoLanaca;
    brojElemenata = 0;
    napravljena = true;
    return Status::Ok;
}

unsigned int HashMapa::IndeksLanca(uint64_t kljuc, unsigned int brojLanaca) {
    // Mesanje bitova, da se i pravilno rasporedjeni kljucevi rasire po celoj tabeli.
    kljuc ^= kljuc >> 33;
    kljuc *= 0xff51afd7ed558ccdULL;
    kljuc ^= kljuc >> 33;
    kljuc *= 0xc4ceb9fe1a85ec53ULL;
    kljuc ^= kljuc >> 33;
    return static_cast<unsigned int>(kljuc & (brojLanaca - 1));
}

HashMapa::Element** HashMapa::NadjiMesto(uint64_t kljuc) {
    Element** mesto = &lanci[IndeksLanca(kljuc, brojLanaca)];
    while (*mesto != NULL && (*mesto)->kljuc != kljuc) {
        mesto = &(*mesto)->sledeci;
    }
    return mesto;
}

void HashMapa::Prosiri() {
    if (brojLanaca >= NAJVISE_LANACA) {
        return;
    }
    unsigned int noviBroj = brojLanaca * 2;
    Element** noviLanci = static_cast<Element**>(calloc(noviBroj, sizeof(Element*)));
    if (noviLanci == NULL) {
        return; // mapa radi i dalje, samo su lanci duzi
    }

    for (unsigned int i = 0; i < brojLanaca; i++) {
        Element* element = lanci[i];
        while (element != NULL) {
            Element* sledeci = element->sledeci;
            unsigned int indeks = IndeksLanca(element->kljuc, noviBroj);
            element->sledeci = noviLanci[indeks];
            noviLanci[indeks] = element;
            element = sledeci;
        }
    }
    free(lanci);
    lanci = noviLanci;
    brojLanaca = noviBroj;
}

Status HashMapa::Dodaj(uint64_t kljuc, void* vrednost) {
    if (!napravljena || vrednost == NULL) {
        return Status::NeispravanParametar;
    }

    Status rezultat = Status::Ok;
    EnterCriticalSection(&pristup);
    if (*NadjiMesto(kljuc) != NULL) {
        rezultat = Status::VecPostoji;
    } else {
        Element* novi = static_cast<Element*>(malloc(sizeof(Element)));
        if (novi == NULL) {
            rezultat = Status::NemaMemorije;
        } else {
            if (brojElemenata >= brojLanaca / 4 * 3) {
                Prosiri();
            }
            unsigned int indeks = IndeksLanca(kljuc, brojLanaca);
            novi->kljuc = kljuc;
            novi->vrednost = vrednost;
            novi->sledeci = lanci[indeks];
            lanci[indeks] = novi;
            brojElemenata++;
        }
    }
    LeaveCriticalSection(&pristup);
    return rezultat;
}

void* HashMapa::Nadji(uint64_t kljuc) {
    if (!napravljena) {
        return NULL;
    }
    EnterCriticalSection(&pristup);
    Element* element = *NadjiMesto(kljuc);
    void* vrednost = element != NULL ? element->vrednost : NULL;
    LeaveCriticalSection(&pristup);
    return vrednost;
}

void* HashMapa::Ukloni(uint64_t kljuc) {
    if (!napravljena) {
        return NULL;
    }
    void* vrednost = NULL;
    EnterCriticalSection(&pristup);
    Element** mesto = NadjiMesto(kljuc);
    Element* element = *mesto;
    if (element != NULL) {
        vrednost = element->vrednost;
        *mesto = element->sledeci;
        free(element);
        brojElemenata--;
    }
    LeaveCriticalSection(&pristup);
    return vrednost;
}

void HashMapa::Obidji(FunkcijaObilaska funkcija, void* kontekst) {
    if (!napravljena || funkcija == NULL) {
        return;
    }
    EnterCriticalSection(&pristup);
    for (unsigned int i = 0; i < brojLanaca; i++) {
        Element** mesto = &lanci[i];
        while (*mesto != NULL) {
            Element* element = *mesto;
            if (funkcija(element->kljuc, element->vrednost, kontekst) == Obilazak::Ukloni) {
                *mesto = element->sledeci;
                free(element);
                brojElemenata--;
            } else {
                mesto = &element->sledeci;
            }
        }
    }
    LeaveCriticalSection(&pristup);
}

unsigned int HashMapa::BrojElemenata() {
    if (!napravljena) {
        return 0;
    }
    EnterCriticalSection(&pristup);
    unsigned int broj = brojElemenata;
    LeaveCriticalSection(&pristup);
    return broj;
}

void HashMapa::Zakljucaj() {
    EnterCriticalSection(&pristup);
}

void HashMapa::Otkljucaj() {
    LeaveCriticalSection(&pristup);
}

void HashMapa::Unisti() {
    if (!napravljena) {
        return;
    }
    napravljena = false;
    for (unsigned int i = 0; i < brojLanaca; i++) {
        Element* element = lanci[i];
        while (element != NULL) {
            Element* sledeci = element->sledeci;
            free(element);
            element = sledeci;
        }
    }
    free(lanci);
    lanci = NULL;
    brojLanaca = 0;
    brojElemenata = 0;
    DeleteCriticalSection(&pristup);
}
