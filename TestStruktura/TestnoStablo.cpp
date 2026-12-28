#include "TestnoStablo.h"

#include <stdio.h>

#include "TestOkvir.h"

static const uint16_t PORTOVA_PO_TESTU = 10;
static uint16_t prviPort = 27100;

void UzmiNovePortove() {
    prviPort = static_cast<uint16_t>(prviPort + PORTOVA_PO_TESTU);
}

uint16_t Port(int pomeraj) {
    return static_cast<uint16_t>(prviPort + pomeraj);
}

void DodajCvor(Konfiguracija* konfiguracija, uint32_t id, uint32_t roditeljId, uint16_t port,
               uint32_t potrosnja) {
    PodaciCvora podaci = {};
    podaci.id = id;
    podaci.roditeljId = roditeljId;
    snprintf(podaci.naziv, sizeof(podaci.naziv), "Cvor_%u", id);
    snprintf(podaci.adresa, sizeof(podaci.adresa), "127.0.0.1");
    podaci.port = port;
    podaci.potrosnja = potrosnja;
    ZAHTEVAJ(konfiguracija->stablo.Dodaj(podaci) == Status::Ok);
}

TestnoStablo::TestnoStablo(uint32_t cekanjeListaMs, uint32_t rezervaMs,
                           const PodesavanjaCvora& podesavanja)
    : konfiguracija(), prekid(CreateEvent(NULL, TRUE, FALSE, NULL)), serveri() {
    ZAHTEVAJ(prekid != NULL);
    UzmiNovePortove();
    konfiguracija.cekanjeListaMs = cekanjeListaMs;
    konfiguracija.rezervaMs = rezervaMs;
    DodajCvor(&konfiguracija, 1, 0, Port(0), 0);
    DodajCvor(&konfiguracija, 2, 1, Port(1), 0);
    DodajCvor(&konfiguracija, 3, 1, Port(2), 0);
    DodajCvor(&konfiguracija, 4, 3, Port(3), 0);
    DodajCvor(&konfiguracija, 10, 2, Port(4), 150);
    DodajCvor(&konfiguracija, 11, 2, Port(4), 90);
    DodajCvor(&konfiguracija, 12, 4, Port(5), 220);
    DodajCvor(&konfiguracija, 13, 4, Port(5), 60);
    ZAHTEVAJ(konfiguracija.stablo.Povezi(NULL) == Status::Ok);

    const uint32_t idServera[BROJ_SERVERA] = { 10, 12, 2, 4, 3, 1 };
    for (int i = 0; i < BROJ_SERVERA; i++) {
        serveri[i] = new ServerCvora();
        ZAHTEVAJ(serveri[i]->Napravi(konfiguracija, idServera[i], podesavanja) == Status::Ok);
    }
}

TestnoStablo::~TestnoStablo() {
    for (int i = BROJ_SERVERA - 1; i >= 0; i--) {
        delete serveri[i];
    }
    CloseHandle(prekid);
}

void TestnoStablo::Pokreni() {
    for (int i = 0; i < BROJ_SERVERA; i++) {
        if (serveri[i] != NULL) {
            ZAHTEVAJ(serveri[i]->Pokreni(prekid) == Status::Ok);
        }
    }
}

void TestnoStablo::Ugasi(MestoServera mesto) {
    delete serveri[mesto];
    serveri[mesto] = NULL;
}

ServerCvora* TestnoStablo::Server(MestoServera mesto) {
    return serveri[mesto];
}

const Konfiguracija& TestnoStablo::Podaci() const {
    return konfiguracija;
}
