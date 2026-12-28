#include "VezeDece.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <new>

#include "Mreza.h"

static const DWORD NAJDUZI_POKUSAJ_MS = 1000;
static const DWORD PAUZA_IZMEDJU_POKUSAJA_MS = 200;

VezeDece::VezeDece()
    : cvor(NULL), veze(NULL), predstavnici(NULL), brojVeza(0), vezaDeteta(NULL) {
}

VezeDece::~VezeDece() {
    delete[] veze;
    free(predstavnici);
    free(vezaDeteta);
}

static bool IstaAdresa(const CvorStabla* a, const CvorStabla* b) {
    return a->podaci.port == b->podaci.port && strcmp(a->podaci.adresa, b->podaci.adresa) == 0;
}

Status VezeDece::Napravi(const CvorStabla* noviCvor) {
    cvor = noviCvor;
    if (cvor->brojDece == 0) {
        return Status::Ok;
    }
    predstavnici = static_cast<const CvorStabla**>(calloc(cvor->brojDece, sizeof(CvorStabla*)));
    vezaDeteta = static_cast<unsigned int*>(calloc(cvor->brojDece, sizeof(unsigned int)));
    if (predstavnici == NULL || vezaDeteta == NULL) {
        return Status::NemaMemorije;
    }

    unsigned int razlicitih = 0;
    for (unsigned int i = 0; i < cvor->brojDece; i++) {
        unsigned int mesto = 0;
        while (mesto < razlicitih && !IstaAdresa(predstavnici[mesto], cvor->deca[i])) {
            mesto++;
        }
        if (mesto == razlicitih) {
            predstavnici[razlicitih] = cvor->deca[i];
            razlicitih++;
        }
        vezaDeteta[i] = mesto;
    }
    if (razlicitih > FD_SETSIZE) {
        return Status::NeispravanParametar;
    }

    veze = new (std::nothrow) Veza[razlicitih];
    if (veze == NULL) {
        return Status::NemaMemorije;
    }
    brojVeza = razlicitih;
    return Status::Ok;
}

/* Vraca koliko je vremena ostalo do roka, ili 0 ako je istekao. */
static DWORD PreostaloDo(ULONGLONG rok) {
    ULONGLONG sada = GetTickCount64();
    return rok > sada ? static_cast<DWORD>(rok - sada) : 0;
}

static DWORD Manje(DWORD a, DWORD b) {
    return a < b ? a : b;
}

bool VezeDece::Povezi(unsigned int mesto, DWORD cekanjeMs) {
    const PodaciCvora& podaci = predstavnici[mesto]->podaci;
    SOCKET soket = INVALID_SOCKET;
    if (PoveziSe(podaci.adresa, podaci.port, cekanjeMs, &soket) != Status::Ok) {
        return false;
    }
    if (veze[mesto].Preuzmi(soket) != Status::Ok) {
        closesocket(soket);
        return false;
    }
    printf("Povezan sa %s:%u\n", podaci.adresa, podaci.port);
    return true;
}

unsigned int VezeDece::PoveziSve(DWORD cekanjeMs, HANDLE prekid) {
    ULONGLONG rok = GetTickCount64() + cekanjeMs;
    unsigned int nepovezanih = 0;
    for (unsigned int i = 0; i < brojVeza; i++) {
        nepovezanih += veze[i].Soket() == INVALID_SOCKET ? 1 : 0;
    }
    while (nepovezanih > 0) {
        unsigned int neprobanih = nepovezanih;
        for (unsigned int i = 0; i < brojVeza; i++) {
            if (veze[i].Soket() != INVALID_SOCKET) {
                continue;
            }
            DWORD preostalo = PreostaloDo(rok);
            if (preostalo == 0 || WaitForSingleObject(prekid, 0) == WAIT_OBJECT_0) {
                return nepovezanih;
            }
            // Bar 1 ms, i kada je veza vise nego preostalih milisekundi.
            DWORD deo = preostalo / neprobanih + 1;
            if (Povezi(i, Manje(Manje(deo, preostalo), NAJDUZI_POKUSAJ_MS))) {
                nepovezanih--;
            }
            neprobanih--;
        }
        if (nepovezanih > 0
            && WaitForSingleObject(prekid, Manje(PAUZA_IZMEDJU_POKUSAJA_MS, PreostaloDo(rok)))
                   == WAIT_OBJECT_0) {
            return nepovezanih;
        }
    }
    return 0;
}

void VezeDece::DodajUSkup(SkupSoketa* skup) {
    for (unsigned int i = 0; i < brojVeza; i++) {
        skup->DodajVezu(&veze[i], true);
    }
}

unsigned int VezeDece::BrojVeza() const {
    return brojVeza;
}

Veza* VezeDece::NaMestu(unsigned int mesto) {
    return veze[mesto].Soket() != INVALID_SOCKET ? &veze[mesto] : NULL;
}

bool VezeDece::KoristiVezu(const CvorStabla* dete, unsigned int mesto) const {
    return dete->roditelj == cvor && vezaDeteta[dete->redniBrojDeteta] == mesto;
}

void VezeDece::Zatvori(unsigned int mesto) {
    const PodaciCvora& podaci = predstavnici[mesto]->podaci;
    printf("Prekinuta je veza sa %s:%u\n", podaci.adresa, podaci.port);
    veze[mesto].Zatvori();
}

bool VezeDece::ImaCeluPoruku() const {
    for (unsigned int i = 0; i < brojVeza; i++) {
        if (veze[i].ImaCeluPoruku()) {
            return true;
        }
    }
    return false;
}

Status VezeDece::Posalji(const CvorStabla* dete, const uint8_t* podaci, uint32_t duzina) {
    return veze[vezaDeteta[dete->redniBrojDeteta]].Posalji(podaci, duzina);
}
