#include "StanjeZahteva.h"

#include <stdlib.h>
#include <string.h>

#include "Rokovi.h"

StanjeZahteva::StanjeZahteva()
    : interniId(0), originalniId(0), posiljalac(), sledeci(NULL), cvor(NULL), cilj(NULL), rok(0),
      deca(NULL), rokovi(NULL), brojDece(0), preostaloDece(0), najranijiRok(0), grana(NULL),
      zbir(0), delovi(NULL), brojDelova(0), neodgovoreni(NULL), brojNeodgovorenih(0) {
}

StanjeZahteva::~StanjeZahteva() {
    free(rokovi);
    free(delovi);
    free(neodgovoreni);
}

Status StanjeZahteva::Napravi(const Konfiguracija& konfiguracija, const CvorStabla* noviCvor,
                              const CvorStabla* noviCilj, ULONGLONG sada, ULONGLONG noviRok) {
    cvor = noviCvor;
    cilj = noviCilj;
    rok = noviRok;
    if (cilj == cvor) {
        deca = cvor->deca;
        brojDece = cvor->brojDece;
    } else {
        grana = konfiguracija.stablo.NadjiGranu(cvor, cilj->podaci.id);
        deca = &grana;
        brojDece = 1;
    }

    // Najveci moguci broj stavki je poznat iz stabla, pa se kasnije nista ne prosiruje.
    rokovi = static_cast<ULONGLONG*>(calloc(brojDece, sizeof(ULONGLONG)));
    neodgovoreni = static_cast<uint32_t*>(calloc(cilj->brojPotrosaca, sizeof(uint32_t)));
    if (cilj->brojUnutrasnjih > 0) {
        delovi = static_cast<DeoRezultata*>(calloc(cilj->brojUnutrasnjih, sizeof(DeoRezultata)));
    }
    if (rokovi == NULL || neodgovoreni == NULL || (cilj->brojUnutrasnjih > 0 && delovi == NULL)) {
        return Status::NemaMemorije;
    }
    if (cilj == cvor) {
        delovi[0].id = cvor->podaci.id;
        brojDelova = 1;
    }

    uint32_t preostalo = rok > sada ? static_cast<uint32_t>(rok - sada) : 0;
    preostaloDece = brojDece;
    najranijiRok = rok;
    for (unsigned int i = 0; i < brojDece; i++) {
        VremeDeteta vreme = IzracunajVremeDeteta(konfiguracija, deca[i], cilj, preostalo);
        if (vreme.saljeSe == 0) {
            ZabeleziNedostupno(i);
            continue;
        }
        rokovi[i] = sada + vreme.cekaSe;
        if (rokovi[i] < najranijiRok) {
            najranijiRok = rokovi[i];
        }
    }
    return Status::Ok;
}

int StanjeZahteva::NadjiDete(const CvorStabla* dete) const {
    unsigned int indeks = cilj == cvor ? dete->redniBrojDeteta : 0;
    if (indeks >= brojDece || deca[indeks] != dete || rokovi[indeks] == 0) {
        return -1;
    }
    return static_cast<int>(indeks);
}

const CvorStabla* StanjeZahteva::TrazenoOd(const CvorStabla* dete) const {
    return cilj == cvor ? dete : cilj;
}

bool StanjeZahteva::DodajOdgovor(const CvorStabla* dete, const Odgovor& odgovor,
                                 ULONGLONG sada) {
    ProveriRokove(sada);
    int indeks = NadjiDete(dete);
    if (indeks < 0) {
        return false;
    }

    const CvorStabla* trazeno = TrazenoOd(dete);
    if (odgovor.status == StatusOdgovora::NepoznatCilj
        || odgovor.brojDelova > trazeno->brojUnutrasnjih
        || odgovor.brojNeodgovorenih > trazeno->brojPotrosaca) {
        ZabeleziNedostupno(static_cast<unsigned int>(indeks));
        return true;
    }

    zbir += odgovor.ukupanZbir;
    if (odgovor.brojDelova > 0) {
        memcpy(delovi + brojDelova, odgovor.delovi, odgovor.brojDelova * sizeof(DeoRezultata));
        brojDelova += odgovor.brojDelova;
    }
    if (odgovor.brojNeodgovorenih > 0) {
        memcpy(neodgovoreni + brojNeodgovorenih, odgovor.neodgovoreni,
               odgovor.brojNeodgovorenih * sizeof(uint32_t));
        brojNeodgovorenih += odgovor.brojNeodgovorenih;
    }
    rokovi[indeks] = 0;
    preostaloDece--;
    return true;
}

void StanjeZahteva::ZabeleziNedostupno(unsigned int indeks) {
    const CvorStabla* trazeno = TrazenoOd(deca[indeks]);
    for (unsigned int i = 0; i < trazeno->brojPotrosaca; i++) {
        neodgovoreni[brojNeodgovorenih] = trazeno->potrosaci[i]->podaci.id;
        brojNeodgovorenih++;
    }
    rokovi[indeks] = 0;
    preostaloDece--;
}

bool StanjeZahteva::OznaciNedostupno(const CvorStabla* dete) {
    int indeks = NadjiDete(dete);
    if (indeks < 0) {
        return false;
    }
    ZabeleziNedostupno(static_cast<unsigned int>(indeks));
    return true;
}

void StanjeZahteva::ProveriRokove(ULONGLONG sada) {
    if (sada < najranijiRok || preostaloDece == 0) {
        return;
    }
    najranijiRok = rok;
    for (unsigned int i = 0; i < brojDece; i++) {
        if (rokovi[i] == 0) {
            continue;
        }
        if (rokovi[i] <= sada || rok <= sada) {
            ZabeleziNedostupno(i);
        } else if (rokovi[i] < najranijiRok) {
            najranijiRok = rokovi[i];
        }
    }
}

bool StanjeZahteva::Zavrsen() const {
    return preostaloDece == 0;
}

void StanjeZahteva::PopuniOdgovor(Odgovor* odgovor) {
    if (cilj == cvor) {
        delovi[0].zbir = zbir;
    }
    odgovor->requestId = originalniId;
    odgovor->senderNodeId = cvor->podaci.id;
    odgovor->status =
        brojNeodgovorenih == 0 ? StatusOdgovora::Potpun : StatusOdgovora::Delimican;
    odgovor->ukupanZbir = zbir;
    odgovor->brojDelova = brojDelova;
    odgovor->brojNeodgovorenih = brojNeodgovorenih;
    odgovor->delovi = delovi;
    odgovor->neodgovoreni = neodgovoreni;
}
