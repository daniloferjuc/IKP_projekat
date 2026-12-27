#include "Poruke.h"

#include <winsock2.h>
#include <stdlib.h>
#include <string.h>

static const uint32_t DUZINA_ZAHTEVA = VELICINA_ZAHTEVA - VELICINA_POLJA_DUZINA;
static const uint32_t DUZINA_ODGOVORA_BEZ_NIZOVA = 30;  // tip i nepromenljivi deo tela
static const uint32_t VELICINA_DELA = 12;
static const uint32_t VELICINA_ID = 4;

/* Funkcije Upisi* upisuju jedno polje i vracaju adresu iza njega. */
static uint8_t* Upisi8(uint8_t* mesto, uint8_t vrednost) {
    *mesto = vrednost;
    return mesto + 1;
}

static uint8_t* Upisi32(uint8_t* mesto, uint32_t vrednost) {
    uint32_t mrezna = htonl(vrednost);
    memcpy(mesto, &mrezna, sizeof(mrezna));
    return mesto + sizeof(mrezna);
}

static uint8_t* Upisi64(uint8_t* mesto, uint64_t vrednost) {
    mesto = Upisi32(mesto, static_cast<uint32_t>(vrednost >> 32));
    return Upisi32(mesto, static_cast<uint32_t>(vrednost & 0xFFFFFFFFu));
}

/* Funkcije Procitaj* citaju jedno polje i vracaju adresu iza njega. */
static const uint8_t* Procitaj8(const uint8_t* mesto, uint8_t* vrednost) {
    *vrednost = *mesto;
    return mesto + 1;
}

static const uint8_t* Procitaj32(const uint8_t* mesto, uint32_t* vrednost) {
    uint32_t mrezna;
    memcpy(&mrezna, mesto, sizeof(mrezna));
    *vrednost = ntohl(mrezna);
    return mesto + sizeof(mrezna);
}

static const uint8_t* Procitaj64(const uint8_t* mesto, uint64_t* vrednost) {
    uint32_t visi;
    uint32_t nizi;
    mesto = Procitaj32(mesto, &visi);
    mesto = Procitaj32(mesto, &nizi);
    *vrednost = (static_cast<uint64_t>(visi) << 32) | nizi;
    return mesto;
}

/* Vraca vrednost polja duzina za odgovor sa zadatim brojem stavki. Racuna se u 64 bita,
   jer brojevi stavki stizu sa mreze i mogu biti bilo koji. */
static uint64_t DuzinaOdgovora(uint32_t brojDelova, uint32_t brojNeodgovorenih) {
    return DUZINA_ODGOVORA_BEZ_NIZOVA + static_cast<uint64_t>(brojDelova) * VELICINA_DELA
           + static_cast<uint64_t>(brojNeodgovorenih) * VELICINA_ID;
}

void UpisiZahtev(const Zahtev& zahtev, uint8_t* bafer) {
    uint8_t* mesto = Upisi32(bafer, DUZINA_ZAHTEVA);
    mesto = Upisi8(mesto, static_cast<uint8_t>(TipPoruke::Zahtev));
    mesto = Upisi64(mesto, zahtev.requestId);
    mesto = Upisi32(mesto, zahtev.ciljniId);
    Upisi32(mesto, zahtev.preostaloMs);
}

uint32_t VelicinaOdgovora(const Odgovor& odgovor) {
    uint64_t duzina = DuzinaOdgovora(odgovor.brojDelova, odgovor.brojNeodgovorenih);
    return duzina > NAJVECA_DUZINA ? 0 : VELICINA_POLJA_DUZINA + static_cast<uint32_t>(duzina);
}

Status UpisiOdgovor(const Odgovor& odgovor, uint8_t* bafer, uint32_t velicinaBafera) {
    uint32_t velicina = VelicinaOdgovora(odgovor);
    if (bafer == NULL || velicina == 0 || velicina > velicinaBafera
        || (odgovor.brojDelova > 0 && odgovor.delovi == NULL)
        || (odgovor.brojNeodgovorenih > 0 && odgovor.neodgovoreni == NULL)) {
        return Status::NeispravanParametar;
    }

    uint8_t* mesto = Upisi32(bafer, velicina - VELICINA_POLJA_DUZINA);
    mesto = Upisi8(mesto, static_cast<uint8_t>(TipPoruke::Odgovor));
    mesto = Upisi64(mesto, odgovor.requestId);
    mesto = Upisi32(mesto, odgovor.senderNodeId);
    mesto = Upisi8(mesto, static_cast<uint8_t>(odgovor.status));
    mesto = Upisi64(mesto, odgovor.ukupanZbir);
    mesto = Upisi32(mesto, odgovor.brojDelova);
    mesto = Upisi32(mesto, odgovor.brojNeodgovorenih);
    for (uint32_t i = 0; i < odgovor.brojDelova; i++) {
        mesto = Upisi32(mesto, odgovor.delovi[i].id);
        mesto = Upisi64(mesto, odgovor.delovi[i].zbir);
    }
    for (uint32_t i = 0; i < odgovor.brojNeodgovorenih; i++) {
        mesto = Upisi32(mesto, odgovor.neodgovoreni[i]);
    }
    return Status::Ok;
}

Status ProcitajTip(const uint8_t* podaci, uint32_t duzina, TipPoruke* tip) {
    if (duzina == 0) {
        return Status::NeispravanFormat;
    }
    if (podaci[0] != static_cast<uint8_t>(TipPoruke::Zahtev)
        && podaci[0] != static_cast<uint8_t>(TipPoruke::Odgovor)) {
        return Status::NeispravanFormat;
    }
    *tip = static_cast<TipPoruke>(podaci[0]);
    return Status::Ok;
}

Status ProcitajZahtev(const uint8_t* podaci, uint32_t duzina, Zahtev* zahtev) {
    if (duzina != DUZINA_ZAHTEVA || podaci[0] != static_cast<uint8_t>(TipPoruke::Zahtev)) {
        return Status::NeispravanFormat;
    }
    const uint8_t* mesto = Procitaj64(podaci + 1, &zahtev->requestId);
    mesto = Procitaj32(mesto, &zahtev->ciljniId);
    Procitaj32(mesto, &zahtev->preostaloMs);
    return Status::Ok;
}

Status ProcitajOdgovor(const uint8_t* podaci, uint32_t duzina, Odgovor* odgovor) {
    if (duzina < DUZINA_ODGOVORA_BEZ_NIZOVA
        || podaci[0] != static_cast<uint8_t>(TipPoruke::Odgovor)) {
        return Status::NeispravanFormat;
    }

    Odgovor procitan = {};
    uint8_t status = 0;
    const uint8_t* mesto = Procitaj64(podaci + 1, &procitan.requestId);
    mesto = Procitaj32(mesto, &procitan.senderNodeId);
    mesto = Procitaj8(mesto, &status);
    mesto = Procitaj64(mesto, &procitan.ukupanZbir);
    mesto = Procitaj32(mesto, &procitan.brojDelova);
    mesto = Procitaj32(mesto, &procitan.brojNeodgovorenih);

    // Tek kada se duzina slaze, brojevima stavki sme da se veruje.
    if (status > static_cast<uint8_t>(StatusOdgovora::NepoznatCilj)
        || DuzinaOdgovora(procitan.brojDelova, procitan.brojNeodgovorenih) != duzina) {
        return Status::NeispravanFormat;
    }
    procitan.status = static_cast<StatusOdgovora>(status);

    if (procitan.brojDelova > 0) {
        procitan.delovi =
            static_cast<DeoRezultata*>(calloc(procitan.brojDelova, sizeof(DeoRezultata)));
    }
    if (procitan.brojNeodgovorenih > 0) {
        procitan.neodgovoreni =
            static_cast<uint32_t*>(calloc(procitan.brojNeodgovorenih, sizeof(uint32_t)));
    }
    if ((procitan.brojDelova > 0 && procitan.delovi == NULL)
        || (procitan.brojNeodgovorenih > 0 && procitan.neodgovoreni == NULL)) {
        OslobodiOdgovor(&procitan);
        return Status::NemaMemorije;
    }

    for (uint32_t i = 0; i < procitan.brojDelova; i++) {
        mesto = Procitaj32(mesto, &procitan.delovi[i].id);
        mesto = Procitaj64(mesto, &procitan.delovi[i].zbir);
    }
    for (uint32_t i = 0; i < procitan.brojNeodgovorenih; i++) {
        mesto = Procitaj32(mesto, &procitan.neodgovoreni[i]);
    }
    *odgovor = procitan;
    return Status::Ok;
}

void OslobodiOdgovor(Odgovor* odgovor) {
    free(odgovor->delovi);
    free(odgovor->neodgovoreni);
    odgovor->delovi = NULL;
    odgovor->neodgovoreni = NULL;
    odgovor->brojDelova = 0;
    odgovor->brojNeodgovorenih = 0;
}
