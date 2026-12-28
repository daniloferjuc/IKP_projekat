#include "UlazneVeze.h"

#include <stdio.h>

#include "Mreza.h"

UlazneVeze::UlazneVeze() : osluskivac(INVALID_SOCKET), mesta() {
    for (unsigned int i = 0; i < NAJVISE_ULAZNIH_VEZA; i++) {
        InitializeCriticalSection(&mesta[i].zastita);
    }
}

UlazneVeze::~UlazneVeze() {
    if (osluskivac != INVALID_SOCKET) {
        closesocket(osluskivac);
    }
    for (unsigned int i = 0; i < NAJVISE_ULAZNIH_VEZA; i++) {
        DeleteCriticalSection(&mesta[i].zastita);
    }
}

Status UlazneVeze::Napravi(const char* adresa, uint16_t port) {
    return NapraviOsluskivac(adresa, port, &osluskivac);
}

void UlazneVeze::DodajUSkup(SkupSoketa* skup, bool primaZahteve, bool primaVeze) {
    if (primaVeze) {
        skup->DodajZaCitanje(osluskivac);
    }
    for (unsigned int i = 0; i < NAJVISE_ULAZNIH_VEZA; i++) {
        skup->DodajVezu(&mesta[i].veza, primaZahteve);
    }
}

void UlazneVeze::PrihvatiNove(const SkupSoketa& skup) {
    if (!skup.MozeCitanje(osluskivac)) {
        return;
    }
    SOCKET nova = INVALID_SOCKET;
    while (PrihvatiVezu(osluskivac, &nova) == Status::Ok) {
        unsigned int mesto = 0;
        while (mesto < NAJVISE_ULAZNIH_VEZA && NaMestu(mesto) != NULL) {
            mesto++;
        }
        if (mesto == NAJVISE_ULAZNIH_VEZA || mesta[mesto].veza.Preuzmi(nova) != Status::Ok) {
            printf("Nova veza nije prihvacena\n");
            closesocket(nova);
        }
    }
}

Veza* UlazneVeze::NaMestu(unsigned int mesto) {
    Veza* veza = &mesta[mesto].veza;
    return veza->Soket() != INVALID_SOCKET ? veza : NULL;
}

Posiljalac UlazneVeze::Oznaka(unsigned int mesto) const {
    Posiljalac posiljalac = { mesto, mesta[mesto].generacija };
    return posiljalac;
}

void UlazneVeze::Zatvori(unsigned int mesto) {
    EnterCriticalSection(&mesta[mesto].zastita);
    mesta[mesto].generacija++;
    mesta[mesto].veza.Zatvori();
    LeaveCriticalSection(&mesta[mesto].zastita);
}

bool UlazneVeze::ImaCeluPoruku() const {
    for (unsigned int i = 0; i < NAJVISE_ULAZNIH_VEZA; i++) {
        if (mesta[i].veza.ImaCeluPoruku()) {
            return true;
        }
    }
    return false;
}

bool UlazneVeze::ImaNeposlatog() {
    for (unsigned int i = 0; i < NAJVISE_ULAZNIH_VEZA; i++) {
        if (mesta[i].veza.CekaSlanje()) {
            return true;
        }
    }
    return false;
}

Status UlazneVeze::Posalji(const Posiljalac& posiljalac, const uint8_t* podaci,
                           uint32_t duzina) {
    Mesto& mesto = mesta[posiljalac.mesto];
    EnterCriticalSection(&mesto.zastita);
    Status status = Status::Zatvoreno;
    if (mesto.generacija == posiljalac.generacija) {
        status = mesto.veza.Posalji(podaci, duzina);
    }
    LeaveCriticalSection(&mesto.zastita);
    return status;
}
