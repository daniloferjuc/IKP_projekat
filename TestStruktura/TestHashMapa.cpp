#include "Testovi.h"

#include <windows.h>

#include "HashMapa.h"
#include "TestOkvir.h"

static const DWORD NAJDUZE_CEKANJE_MS = 60000;

/* Ceka da se zavrse sve niti. Vraca false ako cekanje ne uspe ili istekne. */
static bool SacekajNiti(const HANDLE* niti, DWORD broj) {
    return WaitForMultipleObjects(broj, niti, TRUE, NAJDUZE_CEKANJE_MS) < WAIT_OBJECT_0 + broj;
}

static void TestOsnovneOperacije() {
    HashMapa mapa;
    int prvi = 1;
    int drugi = 2;

    PROVERI(mapa.Napravi(10) == Status::Ok);
    PROVERI(mapa.Nadji(5) == NULL);
    PROVERI(mapa.Dodaj(5, &prvi) == Status::Ok);
    PROVERI(mapa.Dodaj(0, &drugi) == Status::Ok);
    PROVERI(mapa.Nadji(5) == &prvi);
    PROVERI(mapa.Nadji(0) == &drugi);
    PROVERI(mapa.BrojElemenata() == 2);

    PROVERI(mapa.Ukloni(5) == &prvi);
    PROVERI(mapa.Nadji(5) == NULL);
    PROVERI(mapa.Ukloni(5) == NULL);
    PROVERI(mapa.Nadji(0) == &drugi);
    PROVERI(mapa.BrojElemenata() == 1);
}

static void TestDupliKljuc() {
    HashMapa mapa;
    int prvi = 1;
    int drugi = 2;

    PROVERI(mapa.Napravi(10) == Status::Ok);
    PROVERI(mapa.Dodaj(7, &prvi) == Status::Ok);
    PROVERI(mapa.Dodaj(7, &drugi) == Status::VecPostoji);
    PROVERI(mapa.Nadji(7) == &prvi);
    PROVERI(mapa.BrojElemenata() == 1);

    PROVERI(mapa.Ukloni(7) == &prvi);
    PROVERI(mapa.Dodaj(7, &drugi) == Status::Ok);
    PROVERI(mapa.Nadji(7) == &drugi);
}

static void TestNeispravnaUpotreba() {
    HashMapa mapa;
    int broj = 1;

    PROVERI(mapa.Dodaj(1, &broj) == Status::NeispravanParametar);
    PROVERI(mapa.Nadji(1) == NULL);
    PROVERI(mapa.Ukloni(1) == NULL);
    PROVERI(mapa.BrojElemenata() == 0);
    mapa.Unisti();

    PROVERI(mapa.Napravi(0) == Status::Ok);
    PROVERI(mapa.Napravi(0) == Status::NeispravanParametar);
    PROVERI(mapa.Dodaj(1, NULL) == Status::NeispravanParametar);
    PROVERI(mapa.Dodaj(1, &broj) == Status::Ok);

    // Posle unistavanja mapa je prazna i moze ponovo da se napravi.
    mapa.Unisti();
    PROVERI(mapa.Napravi(10) == Status::Ok);
    PROVERI(mapa.Nadji(1) == NULL);
}

/* 10.000 elemenata u maloj pocetnoj tabeli: tabela se vise puta prosiruje, uz kolizije. */
static void TestProsirivanje() {
    const int BROJ = 10000;
    HashMapa mapa;
    int* brojevi = new int[BROJ];
    // Visoki deo kljuca se razlikuje, a niski je cesto isti.
    const uint64_t KORAK = 0x100000001ULL * 1024;

    PROVERI(mapa.Napravi(1) == Status::Ok);
    bool ispravno = true;
    for (int i = 0; i < BROJ; i++) {
        ispravno = ispravno && mapa.Dodaj(i * KORAK, &brojevi[i]) == Status::Ok;
    }
    PROVERI(ispravno);
    PROVERI(mapa.BrojElemenata() == static_cast<unsigned int>(BROJ));

    for (int i = 0; i < BROJ; i++) {
        ispravno = ispravno && mapa.Nadji(i * KORAK) == &brojevi[i];
    }
    PROVERI(ispravno);

    // Uklanjanje svakog drugog ne sme da pokvari ostale u istom lancu.
    for (int i = 0; i < BROJ; i += 2) {
        ispravno = ispravno && mapa.Ukloni(i * KORAK) == &brojevi[i];
    }
    for (int i = 0; i < BROJ; i++) {
        void* ocekivano = i % 2 == 0 ? NULL : &brojevi[i];
        ispravno = ispravno && mapa.Nadji(i * KORAK) == ocekivano;
    }
    PROVERI(ispravno);
    PROVERI(mapa.BrojElemenata() == static_cast<unsigned int>(BROJ / 2));
    delete[] brojevi;
}

/* Uklanja elemente sa vrednoscu manjom od 50, kao sto ce Tajmer nit uklanjati istekle zahteve. */
static Obilazak UkloniManjeOd50(uint64_t, void* vrednost, void* kontekst) {
    (*static_cast<int*>(kontekst))++;
    return *static_cast<int*>(vrednost) < 50 ? Obilazak::Ukloni : Obilazak::Zadrzi;
}

static void TestObilazak() {
    HashMapa mapa;
    int brojevi[100];
    int posecenih = 0;

    PROVERI(mapa.Napravi(10) == Status::Ok);
    for (int i = 0; i < 100; i++) {
        brojevi[i] = i;
        PROVERI(mapa.Dodaj(static_cast<uint64_t>(i), &brojevi[i]) == Status::Ok);
    }
    mapa.Obidji(UkloniManjeOd50, &posecenih);
    PROVERI(posecenih == 100);
    PROVERI(mapa.BrojElemenata() == 50);
    PROVERI(mapa.Nadji(49) == NULL);
    PROVERI(mapa.Nadji(50) == &brojevi[50]);

    posecenih = 0;
    mapa.Obidji(UkloniManjeOd50, &posecenih);
    PROVERI(posecenih == 50);
}

static const DWORD BROJ_NITI = 4;
static const int PO_NITI = 10000;
static const int ZAJEDNICKIH = 5000;
static const uint64_t PRVI_ZAJEDNICKI = 1000000;

/* Stanje zahteva koje sve niti menjaju pod zakljucanom mapom. */
struct Brojac {
    int preostalo;
};

/* Zajednicki podaci za test sa vise niti. */
struct PodaciTestaMape {
    HashMapa mapa;
    Brojac brojaci[ZAJEDNICKIH];
    volatile LONG sledecaNit;
    volatile LONG zavrsenih;
    volatile LONG greske;
};

static DWORD WINAPI NitMape(LPVOID param) {
    PodaciTestaMape* podaci = static_cast<PodaciTestaMape*>(param);
    LONG redniBroj = InterlockedIncrement(&podaci->sledecaNit) - 1;
    uint64_t prvi = static_cast<uint64_t>(redniBroj) * PO_NITI;

    // Svaka nit dodaje, trazi i uklanja svoje kljuceve.
    for (uint64_t kljuc = prvi; kljuc < prvi + PO_NITI; kljuc++) {
        if (podaci->mapa.Dodaj(kljuc, podaci) != Status::Ok) {
            InterlockedIncrement(&podaci->greske);
        }
    }
    for (uint64_t kljuc = prvi; kljuc < prvi + PO_NITI; kljuc++) {
        if (podaci->mapa.Nadji(kljuc) != podaci || podaci->mapa.Ukloni(kljuc) != podaci) {
            InterlockedIncrement(&podaci->greske);
        }
    }

    // Sve niti javljaju odgovor za iste zahteve. Zahtev zavrsava samo poslednja.
    for (int i = 0; i < ZAJEDNICKIH; i++) {
        uint64_t kljuc = PRVI_ZAJEDNICKI + i;
        podaci->mapa.Zakljucaj();
        Brojac* brojac = static_cast<Brojac*>(podaci->mapa.Nadji(kljuc));
        if (brojac == NULL) {
            InterlockedIncrement(&podaci->greske);
        } else {
            brojac->preostalo--;
            if (brojac->preostalo == 0) {
                podaci->mapa.Ukloni(kljuc);
                InterlockedIncrement(&podaci->zavrsenih);
            }
        }
        podaci->mapa.Otkljucaj();
    }
    return 0;
}

static void TestViseNiti() {
    PodaciTestaMape* podaci = new PodaciTestaMape();
    HANDLE niti[BROJ_NITI];

    ZAHTEVAJ(podaci->mapa.Napravi(16) == Status::Ok);
    bool ispravno = true;
    for (int i = 0; i < ZAJEDNICKIH; i++) {
        podaci->brojaci[i].preostalo = static_cast<int>(BROJ_NITI);
        ispravno = ispravno
                   && podaci->mapa.Dodaj(PRVI_ZAJEDNICKI + i, &podaci->brojaci[i]) == Status::Ok;
    }
    PROVERI(ispravno);

    for (DWORD i = 0; i < BROJ_NITI; i++) {
        niti[i] = CreateThread(NULL, 0, NitMape, podaci, 0, NULL);
        ZAHTEVAJ(niti[i] != NULL);
    }
    ZAHTEVAJ(SacekajNiti(niti, BROJ_NITI));

    PROVERI(podaci->greske == 0);
    PROVERI(podaci->zavrsenih == ZAJEDNICKIH);
    PROVERI(podaci->mapa.BrojElemenata() == 0);
    for (DWORD i = 0; i < BROJ_NITI; i++) {
        CloseHandle(niti[i]);
    }
    delete podaci;
}

void TestoviHashMape() {
    PokreniTest("Hash mapa: dodavanje, trazenje i uklanjanje", TestOsnovneOperacije);
    PokreniTest("Hash mapa: dupli kljuc", TestDupliKljuc);
    PokreniTest("Hash mapa: neispravna upotreba", TestNeispravnaUpotreba);
    PokreniTest("Hash mapa: prosirivanje na 10.000 elemenata", TestProsirivanje);
    PokreniTest("Hash mapa: obilazak uz uklanjanje", TestObilazak);
    PokreniTest("Hash mapa: 4 niti i zavrsavanje tacno jednom", TestViseNiti);
}
