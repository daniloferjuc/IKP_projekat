#include "Testovi.h"

#include <stdio.h>
#include <string.h>

#include "../Cvor/Rokovi.h"
#include "../Cvor/StanjeZahteva.h"
#include "TestOkvir.h"

static const ULONGLONG POCETAK = 1000000;

/* Dodaje cvor u stablo konfiguracije. */
static void Dodaj(Konfiguracija* konfiguracija, uint32_t id, uint32_t roditeljId,
                  uint32_t potrosnja) {
    PodaciCvora podaci = {};
    podaci.id = id;
    podaci.roditeljId = roditeljId;
    podaci.potrosnja = potrosnja;
    ZAHTEVAJ(konfiguracija->stablo.Dodaj(podaci) == Status::Ok);
}

/* Stablo sa dijagrama 1 iz dizajna, T = 2000 ms i R = 200 ms. */
static void NapuniPrimer(Konfiguracija* konfiguracija) {
    konfiguracija->cekanjeListaMs = 2000;
    konfiguracija->rezervaMs = 200;
    Dodaj(konfiguracija, 1, 0, 0);
    Dodaj(konfiguracija, 2, 1, 0);
    Dodaj(konfiguracija, 3, 1, 0);
    Dodaj(konfiguracija, 4, 3, 0);
    Dodaj(konfiguracija, 10, 2, 150);
    Dodaj(konfiguracija, 11, 2, 90);
    Dodaj(konfiguracija, 12, 4, 220);
    Dodaj(konfiguracija, 13, 4, 60);
    ZAHTEVAJ(konfiguracija->stablo.Povezi(NULL) == Status::Ok);
}

/* Pravi odgovor bez nizova, kakav salje potrosac. */
static Odgovor OdgovorPotrosaca(uint32_t id, uint64_t potrosnja) {
    Odgovor odgovor = {};
    odgovor.senderNodeId = id;
    odgovor.status = StatusOdgovora::Potpun;
    odgovor.ukupanZbir = potrosnja;
    return odgovor;
}

/* Brojevi iz primera u dizajnu. */
static void TestRokoviIzDizajna() {
    Konfiguracija k;
    NapuniPrimer(&k);
    const CvorStabla* koren = k.stablo.Koren();
    const CvorStabla* region2 = k.stablo.Nadji(3);
    const CvorStabla* podregion = k.stablo.Nadji(4);

    PROVERI(PocetniBudzet(k, koren, koren) == 2600);
    VremeDeteta vreme = IzracunajVremeDeteta(k, k.stablo.Nadji(2), koren, 2600);
    PROVERI(vreme.saljeSe == 2200 && vreme.cekaSe == 2400);
    vreme = IzracunajVremeDeteta(k, region2, koren, 2600);
    PROVERI(vreme.saljeSe == 2400 && vreme.cekaSe == 2600);
    vreme = IzracunajVremeDeteta(k, podregion, region2, 2400);
    PROVERI(vreme.saljeSe == 2200 && vreme.cekaSe == 2400);
    vreme = IzracunajVremeDeteta(k, k.stablo.Nadji(12), podregion, 2200);
    PROVERI(vreme.saljeSe == 2000 && vreme.cekaSe == 2000);

    // Za jedan deo se racuna putanja do njega i dubina ispod njega.
    PROVERI(PocetniBudzet(k, koren, k.stablo.Nadji(2)) == 2400);
    PROVERI(PocetniBudzet(k, koren, podregion) == 2600);
    PROVERI(PocetniBudzet(k, koren, k.stablo.Nadji(10)) == 2400);
    vreme = IzracunajVremeDeteta(k, region2, podregion, 2600);
    PROVERI(vreme.saljeSe == 2400 && vreme.cekaSe == 2600);
}

/* Kasnjenja trose rezervu, a tek kada je potrose, skracuju i vreme potrosaca. */
static void TestRokoviUzKasnjenje() {
    Konfiguracija k;
    NapuniPrimer(&k);
    const CvorStabla* podregion = k.stablo.Nadji(4);
    const CvorStabla* potrosac = k.stablo.Nadji(12);

    PROVERI(IzracunajVremeDeteta(k, potrosac, podregion, 2050).saljeSe == 2000);
    PROVERI(IzracunajVremeDeteta(k, potrosac, podregion, 500).saljeSe == 500);
    PROVERI(IzracunajVremeDeteta(k, potrosac, podregion, 0).saljeSe == 0);

    PROVERI(IzracunajVremeDeteta(k, podregion, k.stablo.Nadji(3), 1000).saljeSe == 800);
    PROVERI(IzracunajVremeDeteta(k, podregion, k.stablo.Nadji(3), 201).saljeSe == 1);
    PROVERI(IzracunajVremeDeteta(k, podregion, k.stablo.Nadji(3), 200).saljeSe == 0);
}

static void TestPotpunRezultat() {
    Konfiguracija k;
    NapuniPrimer(&k);
    const CvorStabla* koren = k.stablo.Koren();
    StanjeZahteva stanje;
    stanje.originalniId = 77;
    ZAHTEVAJ(stanje.Napravi(k, koren, koren, POCETAK, POCETAK + 2600) == Status::Ok);
    PROVERI(!stanje.Zavrsen());

    DeoRezultata delovi2[2] = { { 3, 280 }, { 4, 280 } };
    DeoRezultata delovi1[1] = { { 2, 240 } };
    Odgovor region2 = { 1, 3, StatusOdgovora::Potpun, 280, 2, 0, delovi2, NULL };
    Odgovor region1 = { 1, 2, StatusOdgovora::Potpun, 240, 1, 0, delovi1, NULL };
    PROVERI(stanje.DodajOdgovor(k.stablo.Nadji(3), region2, POCETAK));
    PROVERI(!stanje.Zavrsen());
    PROVERI(stanje.DodajOdgovor(k.stablo.Nadji(2), region1, POCETAK));
    PROVERI(stanje.Zavrsen());

    Odgovor odgovor = {};
    stanje.PopuniOdgovor(&odgovor);
    PROVERI(odgovor.requestId == 77 && odgovor.senderNodeId == 1);
    PROVERI(odgovor.status == StatusOdgovora::Potpun && odgovor.ukupanZbir == 520);
    PROVERI(odgovor.brojNeodgovorenih == 0 && odgovor.brojDelova == 4);
    PROVERI(odgovor.delovi[0].id == 1 && odgovor.delovi[0].zbir == 520);
    PROVERI(odgovor.delovi[1].id == 3 && odgovor.delovi[3].id == 2);
    PROVERI(VelicinaOdgovora(odgovor) == 82);
}

/* Dete se sabira tacno jednom, a posle isteka roka se njegov odgovor ignorise. */
static void TestPonovljenIZakasneoOdgovor() {
    Konfiguracija k;
    NapuniPrimer(&k);
    const CvorStabla* podregion = k.stablo.Nadji(4);
    StanjeZahteva stanje;
    ZAHTEVAJ(stanje.Napravi(k, podregion, podregion, POCETAK, POCETAK + 2200) == Status::Ok);

    PROVERI(stanje.DodajOdgovor(k.stablo.Nadji(12), OdgovorPotrosaca(12, 220), POCETAK));
    PROVERI(!stanje.DodajOdgovor(k.stablo.Nadji(12), OdgovorPotrosaca(12, 220), POCETAK));
    PROVERI(!stanje.OznaciNedostupno(k.stablo.Nadji(12)));

    // Cvor koji nije dete ne sme da utice na zbir.
    PROVERI(!stanje.DodajOdgovor(k.stablo.Nadji(10), OdgovorPotrosaca(10, 150), POCETAK));

    stanje.ProveriRokove(POCETAK + 1999);
    PROVERI(!stanje.Zavrsen());
    stanje.ProveriRokove(POCETAK + 2000);
    PROVERI(stanje.Zavrsen());
    PROVERI(!stanje.DodajOdgovor(k.stablo.Nadji(13), OdgovorPotrosaca(13, 60), POCETAK));

    Odgovor odgovor = {};
    stanje.PopuniOdgovor(&odgovor);
    PROVERI(odgovor.status == StatusOdgovora::Delimican && odgovor.ukupanZbir == 220);
    PROVERI(odgovor.brojNeodgovorenih == 1 && odgovor.neodgovoreni[0] == 13);
    PROVERI(odgovor.brojDelova == 1 && odgovor.delovi[0].id == 4 && odgovor.delovi[0].zbir == 220);
}

/*
 * Odgovor posle roka se ne prihvata ni kada Tajmer nit jos nije proverila rokove, bilo da je
 * istekao rok tog deteta ili rok celog zahteva.
 */
static void TestOdgovorPreTajmera() {
    Konfiguracija k;
    NapuniPrimer(&k);
    const CvorStabla* podregion = k.stablo.Nadji(4);
    StanjeZahteva stanje;
    ZAHTEVAJ(stanje.Napravi(k, podregion, podregion, POCETAK, POCETAK + 2200) == Status::Ok);

    // Rok potrosaca je 2000 ms.
    PROVERI(stanje.DodajOdgovor(k.stablo.Nadji(12), OdgovorPotrosaca(12, 220), POCETAK + 1999));
    PROVERI(!stanje.DodajOdgovor(k.stablo.Nadji(13), OdgovorPotrosaca(13, 60), POCETAK + 2000));
    PROVERI(stanje.Zavrsen());
    Odgovor odgovor = {};
    stanje.PopuniOdgovor(&odgovor);
    PROVERI(odgovor.status == StatusOdgovora::Delimican && odgovor.ukupanZbir == 220);
    PROVERI(odgovor.brojNeodgovorenih == 1 && odgovor.neodgovoreni[0] == 13);

    const CvorStabla* koren = k.stablo.Koren();
    DeoRezultata deo = { 2, 240 };
    Odgovor region1 = { 1, 2, StatusOdgovora::Potpun, 240, 1, 0, &deo, NULL };
    StanjeZahteva istekao;
    ZAHTEVAJ(istekao.Napravi(k, koren, koren, POCETAK, POCETAK + 1000) == Status::Ok);
    PROVERI(!istekao.DodajOdgovor(k.stablo.Nadji(2), region1, POCETAK + 1000));
    PROVERI(istekao.Zavrsen());
    istekao.PopuniOdgovor(&odgovor);
    PROVERI(odgovor.ukupanZbir == 0 && odgovor.brojNeodgovorenih == 4);
}

/* Kada ne odgovori medjucvor, neodgovoreni su svi potrosaci ispod njega. */
static void TestNedostupanMedjucvor() {
    Konfiguracija k;
    NapuniPrimer(&k);
    const CvorStabla* koren = k.stablo.Koren();
    StanjeZahteva stanje;
    ZAHTEVAJ(stanje.Napravi(k, koren, koren, POCETAK, POCETAK + 2600) == Status::Ok);

    // Region 1 je plici, pa mu rok istice pre Regiona 2.
    stanje.ProveriRokove(POCETAK + 2399);
    PROVERI(!stanje.OznaciNedostupno(k.stablo.Nadji(4)));
    stanje.ProveriRokove(POCETAK + 2400);
    PROVERI(!stanje.Zavrsen());
    PROVERI(!stanje.OznaciNedostupno(k.stablo.Nadji(2)));
    PROVERI(stanje.OznaciNedostupno(k.stablo.Nadji(3)));
    PROVERI(stanje.Zavrsen());

    Odgovor odgovor = {};
    stanje.PopuniOdgovor(&odgovor);
    const uint32_t ocekivani[4] = { 10, 11, 12, 13 };
    PROVERI(odgovor.ukupanZbir == 0 && odgovor.brojDelova == 1);
    PROVERI(odgovor.brojNeodgovorenih == 4);
    PROVERI(memcmp(odgovor.neodgovoreni, ocekivani, sizeof(ocekivani)) == 0);
}

/* Cvor iznad trazenog dela samo prosledjuje rezultat i ne dodaje sebe. */
static void TestCiljIspodCvora() {
    Konfiguracija k;
    NapuniPrimer(&k);
    const CvorStabla* koren = k.stablo.Koren();
    const CvorStabla* podregion = k.stablo.Nadji(4);
    const CvorStabla* region2 = k.stablo.Nadji(3);
    DeoRezultata deo = { 4, 280 };
    Odgovor izRegiona = { 1, 3, StatusOdgovora::Potpun, 280, 1, 0, &deo, NULL };
    Odgovor odgovor = {};

    StanjeZahteva uspeh;
    ZAHTEVAJ(uspeh.Napravi(k, koren, podregion, POCETAK, POCETAK + 2600) == Status::Ok);
    PROVERI(!uspeh.OznaciNedostupno(k.stablo.Nadji(2)));
    PROVERI(uspeh.DodajOdgovor(region2, izRegiona, POCETAK));
    PROVERI(uspeh.Zavrsen());
    uspeh.PopuniOdgovor(&odgovor);
    PROVERI(odgovor.senderNodeId == 1 && odgovor.ukupanZbir == 280);
    PROVERI(odgovor.brojDelova == 1 && odgovor.delovi[0].id == 4);

    StanjeZahteva neuspeh;
    ZAHTEVAJ(neuspeh.Napravi(k, koren, podregion, POCETAK, POCETAK + 2600) == Status::Ok);
    PROVERI(neuspeh.OznaciNedostupno(region2));
    neuspeh.PopuniOdgovor(&odgovor);
    PROVERI(odgovor.brojDelova == 0 && odgovor.brojNeodgovorenih == 2);
    PROVERI(odgovor.neodgovoreni[0] == 12 && odgovor.neodgovoreni[1] == 13);

    // Trazeni deo moze da bude i jedan potrosac.
    StanjeZahteva potrosac;
    ZAHTEVAJ(potrosac.Napravi(k, region2, k.stablo.Nadji(12), POCETAK, POCETAK + 2400)
             == Status::Ok);
    PROVERI(potrosac.DodajOdgovor(podregion, OdgovorPotrosaca(4, 220), POCETAK));
    potrosac.PopuniOdgovor(&odgovor);
    PROVERI(odgovor.status == StatusOdgovora::Potpun && odgovor.ukupanZbir == 220);
    PROVERI(odgovor.brojDelova == 0);
}

/* Odgovor sa vise stavki nego sto ih ima u stablu ne sme da izadje van niza. */
static void TestNeispravanOdgovorDeteta() {
    Konfiguracija k;
    NapuniPrimer(&k);
    const CvorStabla* koren = k.stablo.Koren();
    DeoRezultata delovi[3] = { { 2, 1 }, { 2, 1 }, { 2, 1 } };
    uint32_t neodgovoreni[3] = { 10, 11, 12 };
    StanjeZahteva stanje;
    ZAHTEVAJ(stanje.Napravi(k, koren, koren, POCETAK, POCETAK + 2600) == Status::Ok);

    Odgovor previseDelova = { 1, 2, StatusOdgovora::Potpun, 3, 3, 0, delovi, NULL };
    Odgovor nepoznat = { 1, 3, StatusOdgovora::NepoznatCilj, 0, 0, 0, NULL, NULL };
    PROVERI(stanje.DodajOdgovor(k.stablo.Nadji(2), previseDelova, POCETAK));
    PROVERI(stanje.DodajOdgovor(k.stablo.Nadji(3), nepoznat, POCETAK));
    PROVERI(stanje.Zavrsen());
    Odgovor odgovor = {};
    stanje.PopuniOdgovor(&odgovor);
    PROVERI(odgovor.ukupanZbir == 0 && odgovor.brojNeodgovorenih == 4);

    StanjeZahteva drugo;
    ZAHTEVAJ(drugo.Napravi(k, koren, koren, POCETAK, POCETAK + 2600) == Status::Ok);
    Odgovor previse = { 1, 2, StatusOdgovora::Delimican, 5, 0, 3, NULL, neodgovoreni };
    PROVERI(drugo.DodajOdgovor(k.stablo.Nadji(2), previse, POCETAK));
    PROVERI(drugo.OznaciNedostupno(k.stablo.Nadji(3)));
    drugo.PopuniOdgovor(&odgovor);
    PROVERI(odgovor.ukupanZbir == 0 && odgovor.brojNeodgovorenih == 4);
}

/* Zahtev kome je rok vec istekao odmah se zavrsava, a rok zahteva vazi za svu decu. */
static void TestIstekaoZahtev() {
    Konfiguracija k;
    NapuniPrimer(&k);
    const CvorStabla* koren = k.stablo.Koren();
    StanjeZahteva istekao;
    ZAHTEVAJ(istekao.Napravi(k, koren, koren, POCETAK + 5, POCETAK) == Status::Ok);
    PROVERI(istekao.Zavrsen());
    Odgovor odgovor = {};
    istekao.PopuniOdgovor(&odgovor);
    PROVERI(odgovor.brojNeodgovorenih == 4);

    StanjeZahteva stanje;
    ZAHTEVAJ(stanje.Napravi(k, koren, koren, POCETAK, POCETAK + 1000) == Status::Ok);
    stanje.ProveriRokove(POCETAK + 999);
    PROVERI(!stanje.Zavrsen());
    stanje.ProveriRokove(POCETAK + 1000);
    PROVERI(stanje.Zavrsen());
}

void TestoviStanjaZahteva() {
    PokreniTest("Rokovi: primer iz dizajna", TestRokoviIzDizajna);
    PokreniTest("Rokovi: kasnjenje trosi rezervu", TestRokoviUzKasnjenje);
    PokreniTest("Stanje zahteva: potpun rezultat", TestPotpunRezultat);
    PokreniTest("Stanje zahteva: ponovljen i zakasneo odgovor", TestPonovljenIZakasneoOdgovor);
    PokreniTest("Stanje zahteva: odgovor posle roka, pre tajmera", TestOdgovorPreTajmera);
    PokreniTest("Stanje zahteva: nedostupan medjucvor", TestNedostupanMedjucvor);
    PokreniTest("Stanje zahteva: trazeni deo ispod cvora", TestCiljIspodCvora);
    PokreniTest("Stanje zahteva: neispravan odgovor deteta", TestNeispravanOdgovorDeteta);
    PokreniTest("Stanje zahteva: istekao rok", TestIstekaoZahtev);
}
