#include "Testovi.h"

#include <stdio.h>
#include <string.h>

#include "Konfiguracija.h"
#include "TestOkvir.h"

static const char* const PUTANJA = "test_konfiguracija.txt";

static const char* const PRIMER =
    "# Topologija iz dizajna\n"
    "T 2000\n"
    "R 200\n"
    "\n"
    "cvor 1  0 Drzava     127.0.0.1 5000 0\n"
    "cvor 2  1 Region_1   127.0.0.1 5001 0\n"
    "cvor 3  1 Region_2   127.0.0.1 5002 0\n"
    "cvor 4  3 Podregion  127.0.0.1 5003 0\n"
    "cvor 10 2 Potrosac_A 127.0.0.1 5101 150\n"
    "cvor 11 2 Potrosac_B 127.0.0.1 5101 90\n"
    "cvor 12 4 Potrosac_C 127.0.0.1 5102 220\n"
    "cvor 13 4 Potrosac_D 127.0.0.1 5102 60\n";

/* Upisuje tekst u privremeni fajl, ucitava ga kao konfiguraciju i brise fajl. */
static Status UcitajTekst(const char* tekst, Konfiguracija* konfiguracija,
                          GreskaKonfiguracije* greska) {
    FILE* fajl = NULL;
    ZAHTEVAJ(fopen_s(&fajl, PUTANJA, "wb") == 0 && fajl != NULL);
    fputs(tekst, fajl);
    fclose(fajl);
    Status status = UcitajKonfiguraciju(PUTANJA, konfiguracija, greska);
    remove(PUTANJA);
    return status;
}

static void TestIspravna() {
    Konfiguracija konfiguracija;
    GreskaKonfiguracije greska;
    PROVERI(UcitajTekst(PRIMER, &konfiguracija, &greska) == Status::Ok);
    PROVERI(konfiguracija.cekanjeListaMs == 2000);
    PROVERI(konfiguracija.rezervaMs == 200);
    PROVERI(konfiguracija.stablo.BrojCvorova() == 8);

    const CvorStabla* koren = konfiguracija.stablo.Koren();
    const CvorStabla* potrosac = konfiguracija.stablo.Nadji(12);
    ZAHTEVAJ(koren != NULL && potrosac != NULL);
    PROVERI(koren->podaci.id == 1 && koren->visina == 3 && koren->brojPotrosaca == 4);
    PROVERI(potrosac->podaci.roditeljId == 4);
    PROVERI(strcmp(potrosac->podaci.naziv, "Potrosac_C") == 0);
    PROVERI(strcmp(potrosac->podaci.adresa, "127.0.0.1") == 0);
    PROVERI(potrosac->podaci.port == 5102);
    PROVERI(potrosac->podaci.potrosnja == 220);

    PROVERI(konfiguracija.stablo.PoRedu(0) == koren);
    PROVERI(konfiguracija.stablo.PoRedu(7) == konfiguracija.stablo.Nadji(13));
    PROVERI(konfiguracija.stablo.PoRedu(8) == NULL);
}

/* BOM, Windows krajevi redova, tabovi i poslednji red bez kraja ne smeju da smetaju. */
static void TestRazliciteBeline() {
    Konfiguracija konfiguracija;
    PROVERI(UcitajTekst("\xEF\xBB\xBFT 100\r\n  # uvucen komentar\r\n\tR\t10  \r\n\r\n"
                        "cvor\t7 0  Koren\t10.0.0.1 1 0\r\ncvor 8 7 List 10.0.0.2 65535 4294967295",
                        &konfiguracija, NULL) == Status::Ok);
    PROVERI(konfiguracija.cekanjeListaMs == 100 && konfiguracija.rezervaMs == 10);
    ZAHTEVAJ(konfiguracija.stablo.Nadji(8) != NULL);
    PROVERI(konfiguracija.stablo.Nadji(8)->podaci.port == 65535);
    PROVERI(konfiguracija.stablo.Nadji(8)->podaci.potrosnja == 4294967295u);
}

/* Ucitava neispravan tekst i proverava status i mesto greske. */
static void ProveriGresku(const char* tekst, Status ocekivan, unsigned int linija,
                          uint32_t cvorId) {
    Konfiguracija konfiguracija;
    GreskaKonfiguracije greska;
    Status status = UcitajTekst(tekst, &konfiguracija, &greska);
    bool ispravno = status == ocekivan && greska.linija == linija && greska.cvorId == cvorId
                    && greska.opis[0] != '\0' && konfiguracija.stablo.BrojCvorova() == 0;
    if (!ispravno) {
        printf("  Neocekivan ishod: %s, linija %u, cvor %u (%s) za tekst:\n%s\n",
               StatusTekst(status), greska.linija, static_cast<unsigned int>(greska.cvorId),
               greska.opis, tekst);
    }
    PROVERI(ispravno);
}

static void TestNeispravneLinije() {
    const Status FORMAT = Status::NeispravanFormat;
    ProveriGresku("T 100\nR 10\nnesto 1\n", FORMAT, 3, 0);
    ProveriGresku("T abc\n", FORMAT, 1, 0);
    ProveriGresku("T 0\n", FORMAT, 1, 0);
    ProveriGresku("T -5\n", FORMAT, 1, 0);
    ProveriGresku("T 3600001\n", FORMAT, 1, 0);
    ProveriGresku("T 100 200\n", FORMAT, 1, 0);
    ProveriGresku("T 100\nT 100\n", FORMAT, 2, 0);
    ProveriGresku("cvor 1 0 Koren 127.0.0.1 5000\n", FORMAT, 1, 0);
    ProveriGresku("cvor 1 0 Koren 127.0.0.1 5000 0 visak\n", FORMAT, 1, 0);
    ProveriGresku("cvor 1 0 Koren 127.0.0.1 5000 0 a b c d e\n", FORMAT, 1, 0);
    ProveriGresku("cvor 0 0 Koren 127.0.0.1 5000 0\n", FORMAT, 1, 0);
    ProveriGresku("cvor 4294967296 0 Koren 127.0.0.1 5000 0\n", FORMAT, 1, 0);
    ProveriGresku("cvor 1 x Koren 127.0.0.1 5000 0\n", FORMAT, 1, 1);
    ProveriGresku("cvor 1 0 Koren 127.0.0.1 0 0\n", FORMAT, 1, 1);
    ProveriGresku("cvor 1 0 Koren 127.0.0.1 65536 0\n", FORMAT, 1, 1);
    ProveriGresku("cvor 1 0 Koren 127.0.0.1 5000 -1\n", FORMAT, 1, 1);

    char dugacka[700];
    memset(dugacka, 'a', sizeof(dugacka) - 1);
    dugacka[sizeof(dugacka) - 1] = '\0';
    ProveriGresku(dugacka, FORMAT, 1, 0);

    // Naziv od 64 znaka ne moze da stane u polje sa zavrsnom nulom.
    char predugNaziv[160];
    snprintf(predugNaziv, sizeof(predugNaziv), "cvor 1 0 %.64s 127.0.0.1 5000 0\n", dugacka);
    ProveriGresku(predugNaziv, FORMAT, 1, 1);
}

static void TestNeispravnaCelina() {
    ProveriGresku("", Status::NeispravanFormat, 0, 0);
    ProveriGresku("T 100\ncvor 1 0 Koren 127.0.0.1 5000 0\n", Status::NeispravanFormat, 0, 0);
    ProveriGresku("T 100\nR 10\n", Status::NeispravanFormat, 0, 0);
    ProveriGresku("T 100\nR 10\ncvor 1 0 A 127.0.0.1 1 0\ncvor 1 0 B 127.0.0.1 2 0\n",
                  Status::VecPostoji, 0, 1);
    ProveriGresku("T 100\nR 10\ncvor 1 0 A 127.0.0.1 1 0\ncvor 2 9 B 127.0.0.1 2 0\n",
                  Status::NeispravnaStruktura, 0, 2);
    ProveriGresku("T 100\nR 10\ncvor 1 0 A 127.0.0.1 1 0\ncvor 2 0 B 127.0.0.1 2 0\n",
                  Status::NeispravnaStruktura, 0, 2);
    // Potrosac ne sme da deli port sa cvorom koji ima decu.
    ProveriGresku("T 100\nR 10\ncvor 1 0 A 127.0.0.1 1 0\ncvor 2 1 B 127.0.0.1 1 5\n",
                  Status::NeispravnaStruktura, 0, 2);
}

static void TestPozivi() {
    Konfiguracija konfiguracija;
    GreskaKonfiguracije greska;
    PROVERI(UcitajKonfiguraciju("ne_postoji.txt", &konfiguracija, &greska)
            == Status::NijePronadjeno);
    PROVERI(UcitajKonfiguraciju(NULL, &konfiguracija, &greska) == Status::NeispravanParametar);
    PROVERI(UcitajKonfiguraciju(PUTANJA, NULL, &greska) == Status::NeispravanParametar);

    // Posle neuspeha moze ponovo da se ucita, a posle uspeha ne.
    PROVERI(UcitajTekst("T 100\nR 10\ncvor 1 0 A 127.0.0.1 1 0\nlose\n", &konfiguracija, NULL)
            == Status::NeispravanFormat);
    PROVERI(konfiguracija.cekanjeListaMs == 0 && konfiguracija.rezervaMs == 0);
    PROVERI(UcitajTekst(PRIMER, &konfiguracija, NULL) == Status::Ok);
    PROVERI(UcitajTekst(PRIMER, &konfiguracija, NULL) == Status::NeispravanParametar);
    PROVERI(konfiguracija.stablo.BrojCvorova() == 8);
}

void TestoviKonfiguracije() {
    PokreniTest("Konfiguracija: primer iz dizajna", TestIspravna);
    PokreniTest("Konfiguracija: razlicite beline i BOM", TestRazliciteBeline);
    PokreniTest("Konfiguracija: neispravne linije", TestNeispravneLinije);
    PokreniTest("Konfiguracija: neispravna celina", TestNeispravnaCelina);
    PokreniTest("Konfiguracija: neispravni i ponovljeni pozivi", TestPozivi);
}
