#include "Testovi.h"

#include <stdlib.h>
#include <string.h>

#include "Poruke.h"
#include "TestOkvir.h"

/* Bajtovi moraju biti tacno kao u tabelama iz dizajna, i na svakom racunaru isti. */
static void TestBajtoviZahteva() {
    const uint8_t ocekivano[VELICINA_ZAHTEVA] = {
        0x00, 0x00, 0x00, 0x11,                         // duzina = 17
        0x01,                                           // tip = zahtev
        0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, // requestId
        0x00, 0x00, 0x00, 0x03,                         // ciljniId
        0x00, 0x00, 0x09, 0x60                          // preostaloMs = 2400
    };
    Zahtev zahtev = { 0x0102030405060708ULL, 3, 2400 };
    uint8_t bafer[VELICINA_ZAHTEVA];
    UpisiZahtev(zahtev, bafer);
    PROVERI(memcmp(bafer, ocekivano, sizeof(ocekivano)) == 0);

    Zahtev procitan = {};
    TipPoruke tip = TipPoruke::Odgovor;
    const uint8_t* podaci = bafer + VELICINA_POLJA_DUZINA;
    PROVERI(ProcitajTip(podaci, 17, &tip) == Status::Ok && tip == TipPoruke::Zahtev);
    PROVERI(ProcitajZahtev(podaci, 17, &procitan) == Status::Ok);
    PROVERI(procitan.requestId == zahtev.requestId);
    PROVERI(procitan.ciljniId == 3 && procitan.preostaloMs == 2400);
}

static void TestBajtoviOdgovora() {
    const uint8_t ocekivano[50] = {
        0x00, 0x00, 0x00, 0x2E,                         // duzina = 46
        0x02,                                           // tip = odgovor
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, // requestId
        0x00, 0x00, 0x00, 0x04,                         // senderNodeId
        0x00,                                           // status = delimican
        0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x02, // ukupanZbir = 2^32 + 2
        0x00, 0x00, 0x00, 0x01,                         // brojDelova
        0x00, 0x00, 0x00, 0x01,                         // brojNeodgovorenih
        0x00, 0x00, 0x00, 0x04,                         // delovi[0].id
        0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x02, // delovi[0].zbir
        0x00, 0x00, 0x00, 0x0D                          // neodgovoreni[0]
    };
    DeoRezultata deo = { 4, 0x100000002ULL };
    uint32_t neodgovoren = 13;
    Odgovor odgovor = { 5, 4, StatusOdgovora::Delimican, 0x100000002ULL, 1, 1, &deo,
                        &neodgovoren };
    uint8_t bafer[sizeof(ocekivano)];
    PROVERI(VelicinaOdgovora(odgovor) == sizeof(ocekivano));
    PROVERI(UpisiOdgovor(odgovor, bafer, sizeof(bafer)) == Status::Ok);
    PROVERI(memcmp(bafer, ocekivano, sizeof(ocekivano)) == 0);
}

/* Primer iz dizajna: Potrosac D (60 W) nije odgovorio, poruka ima 86 bajtova. */
static void TestPrimerIzDizajna() {
    DeoRezultata delovi[4] = { { 1, 460 }, { 2, 240 }, { 3, 220 }, { 4, 220 } };
    uint32_t neodgovoreni[1] = { 13 };
    Odgovor odgovor = { 77, 1, StatusOdgovora::Potpun, 520, 4, 0, delovi, NULL };
    PROVERI(VelicinaOdgovora(odgovor) == 82);

    odgovor.status = StatusOdgovora::Delimican;
    odgovor.ukupanZbir = 460;
    odgovor.brojNeodgovorenih = 1;
    odgovor.neodgovoreni = neodgovoreni;
    PROVERI(VelicinaOdgovora(odgovor) == 86);

    uint8_t bafer[86];
    PROVERI(UpisiOdgovor(odgovor, bafer, sizeof(bafer)) == Status::Ok);

    Odgovor procitan = {};
    ZAHTEVAJ(ProcitajOdgovor(bafer + VELICINA_POLJA_DUZINA, 82, &procitan) == Status::Ok);
    PROVERI(procitan.requestId == 77 && procitan.senderNodeId == 1);
    PROVERI(procitan.status == StatusOdgovora::Delimican && procitan.ukupanZbir == 460);
    PROVERI(procitan.brojDelova == 4 && procitan.brojNeodgovorenih == 1);
    for (int i = 0; i < 4; i++) {
        PROVERI(procitan.delovi[i].id == delovi[i].id && procitan.delovi[i].zbir == delovi[i].zbir);
    }
    PROVERI(procitan.neodgovoreni[0] == 13);
    OslobodiOdgovor(&procitan);
    PROVERI(procitan.delovi == NULL && procitan.neodgovoreni == NULL);
}

/* Odgovor lista nema nizove. */
static void TestOdgovorLista() {
    Odgovor odgovor = { 9, 12, StatusOdgovora::Potpun, 220, 0, 0, NULL, NULL };
    uint8_t bafer[34];
    PROVERI(VelicinaOdgovora(odgovor) == 34);
    PROVERI(UpisiOdgovor(odgovor, bafer, sizeof(bafer)) == Status::Ok);

    Odgovor procitan = {};
    PROVERI(ProcitajOdgovor(bafer + VELICINA_POLJA_DUZINA, 30, &procitan) == Status::Ok);
    PROVERI(procitan.senderNodeId == 12 && procitan.ukupanZbir == 220);
    PROVERI(procitan.delovi == NULL && procitan.neodgovoreni == NULL);
    OslobodiOdgovor(&procitan);
}

/* Poruke sa mreze mogu biti bilo kakve i ne smeju da izazovu citanje van bafera. */
static void TestNeispravnePoruke() {
    Zahtev zahtev = { 1, 2, 3 };
    Odgovor odgovor = {};
    TipPoruke tip;
    uint8_t bafer[64] = {};
    const uint8_t* podaci = bafer + VELICINA_POLJA_DUZINA;

    PROVERI(ProcitajTip(podaci, 0, &tip) == Status::NeispravanFormat);
    PROVERI(ProcitajTip(podaci, 1, &tip) == Status::NeispravanFormat);

    UpisiZahtev(zahtev, bafer);
    PROVERI(ProcitajZahtev(podaci, 16, &zahtev) == Status::NeispravanFormat);
    PROVERI(ProcitajZahtev(podaci, 18, &zahtev) == Status::NeispravanFormat);
    PROVERI(ProcitajOdgovor(podaci, 17, &odgovor) == Status::NeispravanFormat);

    DeoRezultata deo = { 4, 10 };
    Odgovor ispravan = { 1, 4, StatusOdgovora::Potpun, 10, 1, 0, &deo, NULL };
    PROVERI(UpisiOdgovor(ispravan, bafer, sizeof(bafer)) == Status::Ok);
    PROVERI(ProcitajZahtev(podaci, 42, &zahtev) == Status::NeispravanFormat);
    PROVERI(ProcitajOdgovor(podaci, 29, &odgovor) == Status::NeispravanFormat);
    PROVERI(ProcitajOdgovor(podaci, 41, &odgovor) == Status::NeispravanFormat);
    PROVERI(ProcitajOdgovor(podaci, 43, &odgovor) == Status::NeispravanFormat);

    // Nepoznat status.
    bafer[17] = 3;
    PROVERI(ProcitajOdgovor(podaci, 42, &odgovor) == Status::NeispravanFormat);
    bafer[17] = 1;

    // Ogroman broj delova: 12 * brojDelova u 32 bita bi opet dalo 12.
    bafer[26] = 0x40;
    PROVERI(ProcitajOdgovor(podaci, 42, &odgovor) == Status::NeispravanFormat);
    bafer[26] = 0;
    PROVERI(ProcitajOdgovor(podaci, 42, &odgovor) == Status::Ok);
    OslobodiOdgovor(&odgovor);
}

static void TestGraniceVelicine() {
    // 30 + 4 * N je najvise 1 MiB za N = 262136.
    const uint32_t NAJVISE = (NAJVECA_DUZINA - 30) / 4;
    Odgovor odgovor = { 1, 1, StatusOdgovora::Delimican, 0, 0, NAJVISE, NULL, NULL };
    uint32_t velicina = VelicinaOdgovora(odgovor);
    PROVERI(velicina > 0 && velicina <= NAJVECA_DUZINA + VELICINA_POLJA_DUZINA);

    odgovor.brojNeodgovorenih = NAJVISE + 1;
    PROVERI(VelicinaOdgovora(odgovor) == 0);
    odgovor.brojNeodgovorenih = 0;
    odgovor.brojDelova = UINT32_MAX;
    PROVERI(VelicinaOdgovora(odgovor) == 0);

    uint8_t bafer[34];
    odgovor.brojDelova = 0;
    PROVERI(UpisiOdgovor(odgovor, bafer, 33) == Status::NeispravanParametar);
    PROVERI(UpisiOdgovor(odgovor, NULL, 34) == Status::NeispravanParametar);
    odgovor.brojDelova = 1;
    PROVERI(UpisiOdgovor(odgovor, bafer, sizeof(bafer)) == Status::NeispravanParametar);
}

void TestoviPoruka() {
    PokreniTest("Poruke: bajtovi zahteva", TestBajtoviZahteva);
    PokreniTest("Poruke: bajtovi odgovora", TestBajtoviOdgovora);
    PokreniTest("Poruke: delimican rezultat iz dizajna", TestPrimerIzDizajna);
    PokreniTest("Poruke: odgovor lista", TestOdgovorLista);
    PokreniTest("Poruke: neispravne poruke", TestNeispravnePoruke);
    PokreniTest("Poruke: granice velicine", TestGraniceVelicine);
}
