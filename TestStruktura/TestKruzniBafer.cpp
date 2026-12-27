#include "Testovi.h"

#include <windows.h>

#include "KruzniBafer.h"
#include "TestOkvir.h"

static const DWORD NAJDUZE_CEKANJE_MS = 60000;

/* Ceka da se zavrse sve niti. Vraca false ako cekanje ne uspe ili istekne. */
static bool SacekajNiti(const HANDLE* niti, DWORD broj) {
    return WaitForMultipleObjects(broj, niti, TRUE, NAJDUZE_CEKANJE_MS) < WAIT_OBJECT_0 + broj;
}

static void TestRedosled() {
    KruzniBafer bafer;
    int brojevi[3] = { 10, 20, 30 };
    void* element = NULL;

    PROVERI(bafer.Napravi(3) == Status::Ok);
    for (int i = 0; i < 3; i++) {
        PROVERI(bafer.Dodaj(&brojevi[i]) == Status::Ok);
    }
    PROVERI(bafer.BrojElemenata() == 3);
    for (int i = 0; i < 3; i++) {
        PROVERI(bafer.Uzmi(&element, 0) == Status::Ok);
        PROVERI(element == &brojevi[i]);
    }
    PROVERI(bafer.BrojElemenata() == 0);
}

/* Broj operacija je mnogo veci od kapaciteta, pa indeksi vise puta obidju ceo niz. */
static void TestKruzenje() {
    KruzniBafer bafer;
    int brojevi[1000];
    void* element = NULL;

    PROVERI(bafer.Napravi(7) == Status::Ok);
    int dodato = 0;
    int uzeto = 0;
    bool ispravno = true;
    while (uzeto < 1000) {
        for (int i = 0; i < 5 && dodato < 1000; i++) {
            if (bafer.Dodaj(&brojevi[dodato]) == Status::Ok) {
                dodato++;
            }
        }
        for (int i = 0; i < 3 && uzeto < dodato; i++) {
            Status status = bafer.Uzmi(&element, 0);
            if (status != Status::Ok || element != &brojevi[uzeto]) {
                ispravno = false;
            }
            uzeto++;
        }
    }
    PROVERI(ispravno);
    PROVERI(bafer.BrojElemenata() == 0);
}

static void TestPunIPrazan() {
    KruzniBafer bafer;
    int broj = 1;
    void* element = &broj;

    PROVERI(bafer.Napravi(2) == Status::Ok);
    PROVERI(bafer.Uzmi(&element, 0) == Status::Prazno);
    PROVERI(element == NULL);
    PROVERI(bafer.Uzmi(&element, 20) == Status::Prazno);

    PROVERI(bafer.Dodaj(&broj) == Status::Ok);
    PROVERI(bafer.Dodaj(&broj) == Status::Ok);
    PROVERI(bafer.Dodaj(&broj) == Status::Puno);
    PROVERI(bafer.BrojElemenata() == 2);

    PROVERI(bafer.Uzmi(&element, 0) == Status::Ok);
    PROVERI(bafer.Dodaj(&broj) == Status::Ok);
}

static void TestNeispravnaUpotreba() {
    KruzniBafer bafer;
    int broj = 1;
    void* element = NULL;

    // Pre pravljenja nijedna metoda ne sme da srusi program.
    PROVERI(bafer.Dodaj(&broj) == Status::NeispravanParametar);
    PROVERI(bafer.Uzmi(&element, 0) == Status::NeispravanParametar);
    PROVERI(bafer.BrojElemenata() == 0);
    bafer.Zatvori();
    bafer.Unisti();

    PROVERI(bafer.Napravi(0) == Status::NeispravanParametar);
    PROVERI(bafer.Napravi(4) == Status::Ok);
    PROVERI(bafer.Napravi(4) == Status::NeispravanParametar);
    PROVERI(bafer.Dodaj(NULL) == Status::NeispravanParametar);
    PROVERI(bafer.Uzmi(NULL, 0) == Status::NeispravanParametar);

    // Posle unistavanja moze ponovo da se napravi.
    bafer.Unisti();
    bafer.Unisti();
    PROVERI(bafer.Napravi(1) == Status::Ok);
    PROVERI(bafer.Dodaj(&broj) == Status::Ok);
}

static void TestZatvaranjePrazniRed() {
    KruzniBafer bafer;
    int brojevi[2] = { 1, 2 };
    void* element = NULL;

    PROVERI(bafer.Napravi(4) == Status::Ok);
    PROVERI(bafer.Dodaj(&brojevi[0]) == Status::Ok);
    PROVERI(bafer.Dodaj(&brojevi[1]) == Status::Ok);
    bafer.Zatvori();

    PROVERI(bafer.Dodaj(&brojevi[0]) == Status::Zatvoreno);
    PROVERI(bafer.Uzmi(&element, INFINITE) == Status::Ok && element == &brojevi[0]);
    PROVERI(bafer.Uzmi(&element, INFINITE) == Status::Ok && element == &brojevi[1]);
    PROVERI(bafer.Uzmi(&element, INFINITE) == Status::Zatvoreno);
    PROVERI(bafer.Uzmi(&element, 0) == Status::Zatvoreno);
}

/* Nit koja bez ogranicenja ceka na praznom redu. Izlazni kod je 1 ako je red zatvoren. */
static DWORD WINAPI NitCekanje(LPVOID param) {
    void* element = NULL;
    return static_cast<KruzniBafer*>(param)->Uzmi(&element, INFINITE) == Status::Zatvoreno ? 1 : 0;
}

static void TestZatvaranjeBudiNiti() {
    const DWORD BROJ_NITI = 4;
    KruzniBafer bafer;
    HANDLE niti[BROJ_NITI];

    ZAHTEVAJ(bafer.Napravi(4) == Status::Ok);
    for (DWORD i = 0; i < BROJ_NITI; i++) {
        niti[i] = CreateThread(NULL, 0, NitCekanje, &bafer, 0, NULL);
        ZAHTEVAJ(niti[i] != NULL);
    }
    Sleep(50); // da niti stignu da pocnu cekanje
    bafer.Zatvori();

    ZAHTEVAJ(SacekajNiti(niti, BROJ_NITI));
    for (DWORD i = 0; i < BROJ_NITI; i++) {
        DWORD izlaz = 0;
        PROVERI(GetExitCodeThread(niti[i], &izlaz) && izlaz == 1);
        CloseHandle(niti[i]);
    }
}

static const int PROIZVODJACA = 4;
static const int POTROSACA = 4;
static const int PO_PROIZVODJACU = 25000;

/* Zajednicki podaci za test sa vise niti. */
struct PodaciTestaBafera {
    KruzniBafer bafer;
    volatile LONG uzetoPuta[PROIZVODJACA * PO_PROIZVODJACU];
    volatile LONG sledeciProizvodjac;
    volatile LONG greske;
};

static DWORD WINAPI NitProizvodjac(LPVOID param) {
    PodaciTestaBafera* podaci = static_cast<PodaciTestaBafera*>(param);
    LONG redniBroj = InterlockedIncrement(&podaci->sledeciProizvodjac) - 1;
    volatile LONG* deo = &podaci->uzetoPuta[redniBroj * PO_PROIZVODJACU];

    for (int i = 0; i < PO_PROIZVODJACU; i++) {
        Status status = podaci->bafer.Dodaj(const_cast<LONG*>(&deo[i]));
        while (status == Status::Puno) {
            Sleep(0);
            status = podaci->bafer.Dodaj(const_cast<LONG*>(&deo[i]));
        }
        if (status != Status::Ok) {
            InterlockedIncrement(&podaci->greske);
        }
    }
    return 0;
}

static DWORD WINAPI NitPotrosac(LPVOID param) {
    PodaciTestaBafera* podaci = static_cast<PodaciTestaBafera*>(param);
    void* element = NULL;
    Status status = podaci->bafer.Uzmi(&element, INFINITE);
    while (status == Status::Ok) {
        InterlockedIncrement(static_cast<volatile LONG*>(element));
        status = podaci->bafer.Uzmi(&element, INFINITE);
    }
    if (status != Status::Zatvoreno) {
        InterlockedIncrement(&podaci->greske);
    }
    return 0;
}

/* Svaki od 100.000 elemenata mora da bude uzet tacno jednom. */
static void TestViseNiti() {
    PodaciTestaBafera* podaci = new PodaciTestaBafera();
    HANDLE proizvodjaci[PROIZVODJACA];
    HANDLE potrosaci[POTROSACA];

    ZAHTEVAJ(podaci->bafer.Napravi(64) == Status::Ok);
    for (int i = 0; i < POTROSACA; i++) {
        potrosaci[i] = CreateThread(NULL, 0, NitPotrosac, podaci, 0, NULL);
        ZAHTEVAJ(potrosaci[i] != NULL);
    }
    for (int i = 0; i < PROIZVODJACA; i++) {
        proizvodjaci[i] = CreateThread(NULL, 0, NitProizvodjac, podaci, 0, NULL);
        ZAHTEVAJ(proizvodjaci[i] != NULL);
    }

    ZAHTEVAJ(SacekajNiti(proizvodjaci, PROIZVODJACA));
    podaci->bafer.Zatvori();
    ZAHTEVAJ(SacekajNiti(potrosaci, POTROSACA));

    int neispravnih = 0;
    for (int i = 0; i < PROIZVODJACA * PO_PROIZVODJACU; i++) {
        if (podaci->uzetoPuta[i] != 1) {
            neispravnih++;
        }
    }
    PROVERI(neispravnih == 0);
    PROVERI(podaci->greske == 0);
    PROVERI(podaci->bafer.BrojElemenata() == 0);

    for (int i = 0; i < PROIZVODJACA; i++) {
        CloseHandle(proizvodjaci[i]);
    }
    for (int i = 0; i < POTROSACA; i++) {
        CloseHandle(potrosaci[i]);
    }
    delete podaci;
}

void TestoviKruznogBafera() {
    PokreniTest("Kruzni bafer: redosled FIFO", TestRedosled);
    PokreniTest("Kruzni bafer: kruzenje indeksa", TestKruzenje);
    PokreniTest("Kruzni bafer: pun i prazan red", TestPunIPrazan);
    PokreniTest("Kruzni bafer: neispravna upotreba", TestNeispravnaUpotreba);
    PokreniTest("Kruzni bafer: zatvoren red se prazni", TestZatvaranjePrazniRed);
    PokreniTest("Kruzni bafer: zatvaranje budi niti", TestZatvaranjeBudiNiti);
    PokreniTest("Kruzni bafer: 4 proizvodjaca i 4 potrosaca", TestViseNiti);
}
