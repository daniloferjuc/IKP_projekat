#include "Potrosaci.h"

#include <stdlib.h>
#include <string.h>

Potrosaci::Potrosaci() : potrosaci(NULL), brojPotrosaca(0), pristup() {
    InitializeCriticalSection(&pristup);
}

Potrosaci::~Potrosaci() {
    for (unsigned int i = 0; i < brojPotrosaca; i++) {
        while (potrosaci[i].prvi != NULL) {
            OdlozenOdgovor* odgovor = potrosaci[i].prvi;
            potrosaci[i].prvi = odgovor->sledeci;
            free(odgovor);
        }
    }
    free(potrosaci);
    DeleteCriticalSection(&pristup);
}

Status Potrosaci::Napravi(const Konfiguracija& konfiguracija, const CvorStabla* cvor) {
    const Stablo& stablo = konfiguracija.stablo;
    potrosaci = static_cast<Potrosac*>(
        calloc(stablo.Koren()->brojPotrosaca, sizeof(Potrosac)));
    if (potrosaci == NULL) {
        return Status::NemaMemorije;
    }
    for (unsigned int i = 0; i < stablo.BrojCvorova(); i++) {
        const CvorStabla* kandidat = stablo.PoRedu(i);
        if (kandidat->brojDece == 0 && kandidat->podaci.port == cvor->podaci.port
            && strcmp(kandidat->podaci.adresa, cvor->podaci.adresa) == 0) {
            potrosaci[brojPotrosaca].cvor = kandidat;
            brojPotrosaca++;
        }
    }
    return Status::Ok;
}

Potrosaci::Potrosac* Potrosaci::Nadji(uint32_t id) {
    unsigned int levo = 0;
    unsigned int desno = brojPotrosaca;
    while (levo < desno) {
        unsigned int sredina = levo + (desno - levo) / 2;
        if (potrosaci[sredina].cvor->podaci.id < id) {
            levo = sredina + 1;
        } else {
            desno = sredina;
        }
    }
    return levo < brojPotrosaca && potrosaci[levo].cvor->podaci.id == id ? &potrosaci[levo]
                                                                         : NULL;
}

Status Potrosaci::Podesi(uint32_t id, DWORD kasnjenjeMs, bool iskljucen) {
    Potrosac* potrosac = Nadji(id);
    if (potrosac == NULL) {
        return Status::NijePronadjeno;
    }
    potrosac->kasnjenjeMs = kasnjenjeMs;
    potrosac->iskljucen = iskljucen;
    return Status::Ok;
}

void Potrosaci::DodajNaKraj(Potrosac* potrosac, OdlozenOdgovor* odgovor) {
    if (potrosac->prvi == NULL) {
        potrosac->prvi = odgovor;
    } else {
        potrosac->poslednji->sledeci = odgovor;
    }
    potrosac->poslednji = odgovor;
}

OdlukaPotrosaca Potrosaci::Primi(uint32_t ciljniId, uint64_t requestId,
                                 const Posiljalac& posiljalac, ULONGLONG rok,
                                 const CvorStabla** potrosac) {
    Potrosac* trazeni = Nadji(ciljniId);
    *potrosac = trazeni != NULL ? trazeni->cvor : NULL;
    if (trazeni == NULL || (!trazeni->iskljucen && trazeni->kasnjenjeMs == 0)) {
        return OdlukaPotrosaca::OdgovoriOdmah;
    }
    if (trazeni->iskljucen) {
        return OdlukaPotrosaca::NeOdgovaraj;
    }

    OdlozenOdgovor* odgovor = static_cast<OdlozenOdgovor*>(calloc(1, sizeof(OdlozenOdgovor)));
    if (odgovor == NULL) {
        return OdlukaPotrosaca::NeOdgovaraj;
    }
    odgovor->posiljalac = posiljalac;
    odgovor->requestId = requestId;
    odgovor->potrosac = trazeni->cvor;
    odgovor->rok = rok;

    EnterCriticalSection(&pristup);
    // Vreme se cita unutar kriticne sekcije, da bi red ostao sortiran.
    odgovor->vremeSlanja = GetTickCount64() + trazeni->kasnjenjeMs;
    DodajNaKraj(trazeni, odgovor);
    LeaveCriticalSection(&pristup);
    return OdlukaPotrosaca::OdgovoriKasnije;
}

OdlozenOdgovor* Potrosaci::UzmiDospele(ULONGLONG sada) {
    OdlozenOdgovor* dospeli = NULL;
    EnterCriticalSection(&pristup);
    for (unsigned int i = 0; i < brojPotrosaca; i++) {
        while (potrosaci[i].prvi != NULL && potrosaci[i].prvi->vremeSlanja <= sada) {
            OdlozenOdgovor* odgovor = potrosaci[i].prvi;
            potrosaci[i].prvi = odgovor->sledeci;
            odgovor->sledeci = dospeli;
            dospeli = odgovor;
        }
    }
    LeaveCriticalSection(&pristup);
    return dospeli;
}

void Potrosaci::OdbaciZakasnele() {
    EnterCriticalSection(&pristup);
    for (unsigned int i = 0; i < brojPotrosaca; i++) {
        OdlozenOdgovor* preostali = potrosaci[i].prvi;
        potrosaci[i].prvi = NULL;
        potrosaci[i].poslednji = NULL;
        while (preostali != NULL) {
            OdlozenOdgovor* odgovor = preostali;
            preostali = odgovor->sledeci;
            odgovor->sledeci = NULL;
            if (odgovor->vremeSlanja >= odgovor->rok) {
                free(odgovor);
            } else {
                DodajNaKraj(&potrosaci[i], odgovor);
            }
        }
    }
    LeaveCriticalSection(&pristup);
}

bool Potrosaci::ImaOdlozenih() {
    bool ima = false;
    EnterCriticalSection(&pristup);
    for (unsigned int i = 0; i < brojPotrosaca && !ima; i++) {
        ima = potrosaci[i].prvi != NULL;
    }
    LeaveCriticalSection(&pristup);
    return ima;
}
