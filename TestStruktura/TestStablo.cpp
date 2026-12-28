#include "Testovi.h"

#include <stdio.h>
#include <string.h>

#include "Stablo.h"
#include "TestOkvir.h"

/* Dodaje cvor sa zadatim vezama. Naziv se pravi od ID-ja. */
static Status DodajCvor(Stablo* stablo, uint32_t id, uint32_t roditeljId, uint32_t potrosnja) {
    PodaciCvora podaci = {};
    podaci.id = id;
    podaci.roditeljId = roditeljId;
    podaci.port = static_cast<uint16_t>(5000 + id % 1000);
    podaci.potrosnja = potrosnja;
    snprintf(podaci.naziv, sizeof(podaci.naziv), "Cvor_%u", static_cast<unsigned int>(id));
    snprintf(podaci.adresa, sizeof(podaci.adresa), "127.0.0.1");
    return stablo->Dodaj(podaci);
}

/*
 * Stablo iz dizajna (dijagram 1), namerno dodato van redosleda:
 *   1 Drzava: 2 Region 1 (potrosaci 10 i 11), 3 Region 2: 4 Podregion (potrosaci 12 i 13)
 */
static void NapuniPrimer(Stablo* stablo) {
    PROVERI(DodajCvor(stablo, 13, 4, 60) == Status::Ok);
    PROVERI(DodajCvor(stablo, 4, 3, 0) == Status::Ok);
    PROVERI(DodajCvor(stablo, 10, 2, 150) == Status::Ok);
    PROVERI(DodajCvor(stablo, 1, 0, 0) == Status::Ok);
    PROVERI(DodajCvor(stablo, 12, 4, 220) == Status::Ok);
    PROVERI(DodajCvor(stablo, 3, 1, 0) == Status::Ok);
    PROVERI(DodajCvor(stablo, 11, 2, 90) == Status::Ok);
    PROVERI(DodajCvor(stablo, 2, 1, 0) == Status::Ok);
}

/* Sabira potrosnju svih potrosaca ispod cvora. */
static uint64_t ZbirPotrosaca(const CvorStabla* cvor) {
    uint64_t zbir = 0;
    for (unsigned int i = 0; i < cvor->brojPotrosaca; i++) {
        zbir += cvor->potrosaci[i]->podaci.potrosnja;
    }
    return zbir;
}

static void TestPovezivanje() {
    Stablo stablo;
    NapuniPrimer(&stablo);
    PROVERI(stablo.Koren() == NULL);
    PROVERI(stablo.Povezi(NULL) == Status::Ok);
    PROVERI(stablo.BrojCvorova() == 8);

    const CvorStabla* koren = stablo.Koren();
    PROVERI(koren != NULL);
    if (koren == NULL) {
        return;
    }
    PROVERI(koren->podaci.id == 1);
    PROVERI(koren->roditelj == NULL);
    PROVERI(koren->brojDece == 2);
    PROVERI(koren->deca[0] == stablo.Nadji(2));
    PROVERI(koren->deca[1] == stablo.Nadji(3));
    PROVERI(stablo.Nadji(12)->roditelj == stablo.Nadji(4));
    PROVERI(stablo.Nadji(12)->brojDece == 0);
    PROVERI(strcmp(stablo.Nadji(12)->podaci.naziv, "Cvor_12") == 0);
    PROVERI(stablo.Nadji(12)->podaci.port == 5012);
    PROVERI(stablo.Nadji(99) == NULL);
    PROVERI(stablo.Nadji(0) == NULL);
}

/* Od visine zavise rokovi, pa vrednosti moraju da budu iste kao u primeru iz dizajna. */
static void TestVisinaIDubina() {
    Stablo stablo;
    NapuniPrimer(&stablo);
    PROVERI(stablo.Povezi(NULL) == Status::Ok);
    PROVERI(stablo.Nadji(1)->visina == 3 && stablo.Nadji(1)->dubina == 0);
    PROVERI(stablo.Nadji(2)->visina == 1 && stablo.Nadji(2)->dubina == 1);
    PROVERI(stablo.Nadji(3)->visina == 2 && stablo.Nadji(3)->dubina == 1);
    PROVERI(stablo.Nadji(4)->visina == 1 && stablo.Nadji(4)->dubina == 2);
    PROVERI(stablo.Nadji(10)->visina == 0 && stablo.Nadji(10)->dubina == 2);
    PROVERI(stablo.Nadji(13)->visina == 0 && stablo.Nadji(13)->dubina == 3);
}

static void TestPotrosaci() {
    Stablo stablo;
    NapuniPrimer(&stablo);
    PROVERI(stablo.Povezi(NULL) == Status::Ok);
    PROVERI(stablo.Nadji(1)->brojPotrosaca == 4 && ZbirPotrosaca(stablo.Nadji(1)) == 520);
    PROVERI(stablo.Nadji(2)->brojPotrosaca == 2 && ZbirPotrosaca(stablo.Nadji(2)) == 240);
    PROVERI(stablo.Nadji(3)->brojPotrosaca == 2 && ZbirPotrosaca(stablo.Nadji(3)) == 280);
    PROVERI(stablo.Nadji(4)->potrosaci[0] == stablo.Nadji(12));
    PROVERI(stablo.Nadji(4)->potrosaci[1] == stablo.Nadji(13));
    PROVERI(stablo.Nadji(11)->brojPotrosaca == 1);
    PROVERI(stablo.Nadji(1)->brojUnutrasnjih == 4);
    PROVERI(stablo.Nadji(3)->brojUnutrasnjih == 2);
    PROVERI(stablo.Nadji(11)->brojUnutrasnjih == 0);
    PROVERI(stablo.Nadji(11)->potrosaci[0] == stablo.Nadji(11));
}

static void TestRutiranje() {
    Stablo stablo;
    NapuniPrimer(&stablo);
    PROVERI(stablo.Povezi(NULL) == Status::Ok);
    const CvorStabla* koren = stablo.Koren();
    PROVERI(stablo.NadjiGranu(koren, 13) == stablo.Nadji(3));
    PROVERI(stablo.NadjiGranu(koren, 10) == stablo.Nadji(2));
    PROVERI(stablo.NadjiGranu(koren, 2) == stablo.Nadji(2));
    PROVERI(stablo.NadjiGranu(stablo.Nadji(3), 13) == stablo.Nadji(4));

    // Nema grane do samog sebe, do druge grane, do pretka ni do nepostojeceg cvora.
    PROVERI(stablo.NadjiGranu(koren, 1) == NULL);
    PROVERI(stablo.NadjiGranu(stablo.Nadji(2), 13) == NULL);
    PROVERI(stablo.NadjiGranu(stablo.Nadji(4), 1) == NULL);
    PROVERI(stablo.NadjiGranu(koren, 99) == NULL);
    PROVERI(stablo.NadjiGranu(NULL, 13) == NULL);
}

static void TestNeispravneTopologije() {
    uint32_t sporniId = 0;

    Stablo prazno;
    PROVERI(prazno.Povezi(&sporniId) == Status::Prazno);
    PROVERI(DodajCvor(&prazno, 0, 0, 0) == Status::NeispravanParametar);

    Stablo dupliId;
    DodajCvor(&dupliId, 1, 0, 0);
    DodajCvor(&dupliId, 5, 1, 10);
    DodajCvor(&dupliId, 5, 1, 20);
    PROVERI(dupliId.Povezi(&sporniId) == Status::VecPostoji && sporniId == 5);
    PROVERI(dupliId.Koren() == NULL);
    PROVERI(dupliId.Nadji(5) == NULL);

    Stablo bezRoditelja;
    DodajCvor(&bezRoditelja, 1, 0, 0);
    DodajCvor(&bezRoditelja, 6, 77, 10);
    PROVERI(bezRoditelja.Povezi(&sporniId) == Status::NijePronadjeno && sporniId == 6);

    Stablo dvaKorena;
    DodajCvor(&dvaKorena, 1, 0, 0);
    DodajCvor(&dvaKorena, 2, 0, 0);
    PROVERI(dvaKorena.Povezi(&sporniId) == Status::NeispravnaStruktura && sporniId == 2);

    Stablo bezKorena;
    DodajCvor(&bezKorena, 1, 2, 0);
    DodajCvor(&bezKorena, 2, 1, 0);
    PROVERI(bezKorena.Povezi(&sporniId) == Status::NeispravnaStruktura && sporniId == 0);

    Stablo ciklus;
    DodajCvor(&ciklus, 1, 0, 0);
    DodajCvor(&ciklus, 2, 3, 0);
    DodajCvor(&ciklus, 3, 2, 0);
    PROVERI(ciklus.Povezi(&sporniId) == Status::NeispravnaStruktura && sporniId == 2);

    Stablo potrosnjaVanLista;
    DodajCvor(&potrosnjaVanLista, 1, 0, 100);
    DodajCvor(&potrosnjaVanLista, 2, 1, 10);
    PROVERI(potrosnjaVanLista.Povezi(&sporniId) == Status::NeispravnaStruktura && sporniId == 1);
}

static void TestPonovnaUpotreba() {
    Stablo stablo;
    NapuniPrimer(&stablo);

    // Posle neuspelog povezivanja cvorovi mogu da se dopune.
    PROVERI(DodajCvor(&stablo, 21, 20, 5) == Status::Ok);
    PROVERI(stablo.Povezi(NULL) == Status::NijePronadjeno);
    PROVERI(DodajCvor(&stablo, 20, 1, 0) == Status::Ok);
    PROVERI(stablo.Povezi(NULL) == Status::Ok);
    PROVERI(ZbirPotrosaca(stablo.Koren()) == 525);

    // Povezano stablo se vise ne menja.
    PROVERI(DodajCvor(&stablo, 30, 1, 0) == Status::NeispravanParametar);
    PROVERI(stablo.Povezi(NULL) == Status::NeispravanParametar);

    stablo.Unisti();
    PROVERI(stablo.Koren() == NULL && stablo.BrojCvorova() == 0);
    NapuniPrimer(&stablo);
    PROVERI(stablo.Povezi(NULL) == Status::Ok);
    PROVERI(ZbirPotrosaca(stablo.Koren()) == 520);
}

/* Topologija kao u stress testu: 10 regiona sa po 100 potrosaca. */
static void TestHiljaduPotrosaca() {
    Stablo stablo;
    bool ispravno = DodajCvor(&stablo, 1, 0, 0) == Status::Ok;
    for (uint32_t region = 0; region < 10; region++) {
        ispravno = ispravno && DodajCvor(&stablo, 10 + region, 1, 0) == Status::Ok;
        for (uint32_t i = 0; i < 100; i++) {
            uint32_t id = 1000 + region * 100 + i;
            ispravno = ispravno && DodajCvor(&stablo, id, 10 + region, 5) == Status::Ok;
        }
    }
    PROVERI(ispravno);
    PROVERI(stablo.Povezi(NULL) == Status::Ok);
    PROVERI(stablo.BrojCvorova() == 1011);
    PROVERI(stablo.Koren()->brojPotrosaca == 1000);
    PROVERI(ZbirPotrosaca(stablo.Koren()) == 5000);
    for (uint32_t region = 0; region < 10; region++) {
        const CvorStabla* cvor = stablo.Nadji(10 + region);
        PROVERI(cvor->brojPotrosaca == 100);
        PROVERI(cvor->potrosaci[0]->podaci.id == 1000 + region * 100);
        PROVERI(stablo.NadjiGranu(stablo.Koren(), 1000 + region * 100 + 99) == cvor);
    }
}

/* Lanac od 100.000 nivoa ne sme da prepuni stek. */
static void TestDubokoStablo() {
    const uint32_t NIVOA = 100000;
    Stablo stablo;
    bool ispravno = true;
    for (uint32_t id = 1; id <= NIVOA; id++) {
        ispravno = ispravno && DodajCvor(&stablo, id, id - 1, id == NIVOA ? 7 : 0) == Status::Ok;
    }
    PROVERI(ispravno);
    PROVERI(stablo.Povezi(NULL) == Status::Ok);
    PROVERI(stablo.Koren()->visina == NIVOA - 1);
    PROVERI(ZbirPotrosaca(stablo.Koren()) == 7);
    PROVERI(stablo.NadjiGranu(stablo.Koren(), NIVOA) == stablo.Nadji(2));
}

void TestoviStabla() {
    PokreniTest("Stablo: povezivanje roditelja i dece", TestPovezivanje);
    PokreniTest("Stablo: visina i dubina", TestVisinaIDubina);
    PokreniTest("Stablo: potrosaci po grani", TestPotrosaci);
    PokreniTest("Stablo: rutiranje ID -> grana", TestRutiranje);
    PokreniTest("Stablo: neispravne topologije", TestNeispravneTopologije);
    PokreniTest("Stablo: ponovna upotreba", TestPonovnaUpotreba);
    PokreniTest("Stablo: 1.000 potrosaca", TestHiljaduPotrosaca);
    PokreniTest("Stablo: 100.000 nivoa", TestDubokoStablo);
}
