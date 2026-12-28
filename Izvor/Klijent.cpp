#include "Klijent.h"

#include <limits.h>
#include <stdlib.h>

#include "Ispis.h"
#include "Mreza.h"
#include "SkupSoketa.h"

static const DWORD CEKANJE_POVEZIVANJA_MS = 3000;
static const DWORD CEKANJE_SELECTA_MS = 20;

/* Koliko duze od budzeta korena Izvor ceka, pre nego sto zakljuci da koren ne odgovara. */
static const DWORD DODATNO_CEKANJE_MS = 5000;

Klijent::Klijent()
    : konfiguracija(NULL), veza(), uToku(), statistika(), poslednjiId(0), najviseUToku(0),
      ispisuj(false), otkucajaUSekundi(1), slobodnaMesta(NULL), vezaPrekinuta(NULL), kraj(NULL),
      nit(NULL) {
}

Klijent::~Klijent() {
    Zatvori();
}

Status Klijent::Povezi(const Konfiguracija& novaKonfiguracija, unsigned int noviNajviseUToku,
                       bool ispisujOdgovore) {
    if (nit != NULL || noviNajviseUToku == 0
        || noviNajviseUToku > static_cast<unsigned int>(LONG_MAX)) {
        return Status::NeispravanParametar;
    }
    konfiguracija = &novaKonfiguracija;
    najviseUToku = noviNajviseUToku;
    ispisuj = ispisujOdgovore;
    LARGE_INTEGER ucestalost;
    QueryPerformanceFrequency(&ucestalost);
    otkucajaUSekundi = ucestalost.QuadPart;

    Status status = uToku.Napravi(najviseUToku);
    if (status != Status::Ok) {
        return status;
    }
    LONG mesta = static_cast<LONG>(najviseUToku);
    slobodnaMesta = CreateSemaphore(NULL, mesta, mesta, NULL);
    vezaPrekinuta = CreateEvent(NULL, TRUE, FALSE, NULL);
    kraj = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (slobodnaMesta == NULL || vezaPrekinuta == NULL || kraj == NULL) {
        return Status::GreskaSistema;
    }

    const PodaciCvora& koren = konfiguracija->stablo.Koren()->podaci;
    SOCKET soket = INVALID_SOCKET;
    status = PoveziSe(koren.adresa, koren.port, CEKANJE_POVEZIVANJA_MS, &soket);
    if (status != Status::Ok) {
        return status;
    }
    status = veza.Preuzmi(soket);
    if (status != Status::Ok) {
        closesocket(soket);
        return status;
    }
    nit = CreateThread(NULL, 0, NitOdgovori, this, 0, NULL);
    return nit != NULL ? Status::Ok : Status::GreskaSistema;
}

Status Klijent::ZauzmiMesto() {
    // Najduzi budzet ima zahtev za celo stablo.
    DWORD najduze = konfiguracija->cekanjeListaMs
                    + konfiguracija->stablo.Koren()->visina * konfiguracija->rezervaMs
                    + DODATNO_CEKANJE_MS;
    HANDLE dogadjaji[2] = { vezaPrekinuta, slobodnaMesta };
    switch (WaitForMultipleObjects(2, dogadjaji, FALSE, najduze)) {
    case WAIT_OBJECT_0:
        return Status::Zatvoreno;
    case WAIT_OBJECT_0 + 1:
        return Status::Ok;
    default:
        return Status::Prazno;
    }
}

Status Klijent::Posalji(uint32_t ciljniId) {
    Status status = ZauzmiMesto();
    if (status != Status::Ok) {
        return status;
    }
    ZahtevUToku* zapis = static_cast<ZahtevUToku*>(calloc(1, sizeof(ZahtevUToku)));
    if (zapis == NULL) {
        ReleaseSemaphore(slobodnaMesta, 1, NULL);
        return Status::NemaMemorije;
    }
    LARGE_INTEGER sada;
    QueryPerformanceCounter(&sada);
    zapis->ciljniId = ciljniId;
    zapis->vremeSlanja = sada.QuadPart;

    // Upis ide pre slanja, jer odgovor moze da stigne pre povratka iz metode Veza::Posalji.
    uint64_t requestId = ++poslednjiId;
    status = uToku.Dodaj(requestId, zapis);
    if (status != Status::Ok) {
        free(zapis);
        ReleaseSemaphore(slobodnaMesta, 1, NULL);
        return status;
    }
    Zahtev zahtev = { requestId, ciljniId, 0 };
    uint8_t bafer[VELICINA_ZAHTEVA];
    UpisiZahtev(zahtev, bafer);
    if (veza.Posalji(bafer, sizeof(bafer)) != Status::Ok) {
        return Status::Zatvoreno; // zapis oslobadja Zatvori
    }
    statistika.poslato++;
    return Status::Ok;
}

Status Klijent::SacekajSve() {
    // Kada su sva mesta na semaforu slobodna, svi odgovori su stigli.
    unsigned int zauzeto = 0;
    Status status = Status::Ok;
    while (zauzeto < najviseUToku && status == Status::Ok) {
        status = ZauzmiMesto();
        if (status == Status::Ok) {
            zauzeto++;
        }
    }
    if (zauzeto > 0) {
        ReleaseSemaphore(slobodnaMesta, static_cast<LONG>(zauzeto), NULL);
    }
    return status;
}

void Klijent::Zatvori() {
    if (nit != NULL) {
        SetEvent(kraj);
        WaitForSingleObject(nit, INFINITE);
        CloseHandle(nit);
        nit = NULL;
    }
    veza.Zatvori();
    uToku.Obidji(OslobodiZahtev, NULL);

    HANDLE* objekti[3] = { &slobodnaMesta, &vezaPrekinuta, &kraj };
    for (int i = 0; i < 3; i++) {
        if (*objekti[i] != NULL) {
            CloseHandle(*objekti[i]);
            *objekti[i] = NULL;
        }
    }
}

const StatistikaKlijenta& Klijent::Statistika() const {
    return statistika;
}

Obilazak Klijent::OslobodiZahtev(uint64_t, void* vrednost, void*) {
    free(vrednost);
    return Obilazak::Ukloni;
}

DWORD WINAPI Klijent::NitOdgovori(LPVOID parametar) {
    static_cast<Klijent*>(parametar)->PrimajOdgovore();
    return 0;
}

void Klijent::PrimajOdgovore() {
    SkupSoketa skup;
    while (WaitForSingleObject(kraj, 0) == WAIT_TIMEOUT) {
        skup.Isprazni();
        skup.DodajVezu(&veza, true);
        skup.Cekaj(CEKANJE_SELECTA_MS);
        bool ziva = OdrzavajVezu(&veza, skup);
        if (ziva && skup.MozeCitanje(veza.Soket())) {
            ziva = ProcitajPrispele();
        }
        if (!ziva) {
            veza.Prekini();
            SetEvent(vezaPrekinuta);
            return;
        }
    }
}

bool Klijent::ProcitajPrispele() {
    while (true) {
        const uint8_t* podaci = NULL;
        uint32_t duzina = 0;
        Status status = veza.Primi(&podaci, &duzina);
        if (status == Status::Prazno) {
            return true;
        }
        TipPoruke tip = TipPoruke::Zahtev;
        Odgovor odgovor = {};
        if (status != Status::Ok || ProcitajTip(podaci, duzina, &tip) != Status::Ok
            || tip != TipPoruke::Odgovor
            || ProcitajOdgovor(podaci, duzina, &odgovor) != Status::Ok) {
            return false;
        }
        ObradiOdgovor(odgovor);
        OslobodiOdgovor(&odgovor);
    }
}

/* Racuna koliki zbir treba da bude, na osnovu konfiguracije i spiska neodgovorenih. */
static uint64_t OcekivaniZbir(const Stablo& stablo, const CvorStabla* cilj,
                              const Odgovor& odgovor) {
    uint64_t zbir = 0;
    for (unsigned int i = 0; i < cilj->brojPotrosaca; i++) {
        zbir += cilj->potrosaci[i]->podaci.potrosnja;
    }
    for (uint32_t i = 0; i < odgovor.brojNeodgovorenih; i++) {
        const CvorStabla* potrosac = stablo.Nadji(odgovor.neodgovoreni[i]);
        zbir -= potrosac != NULL ? potrosac->podaci.potrosnja : 0;
    }
    return zbir;
}

void Klijent::ObradiOdgovor(const Odgovor& odgovor) {
    LARGE_INTEGER sada;
    QueryPerformanceCounter(&sada);
    ZahtevUToku* zapis = static_cast<ZahtevUToku*>(uToku.Ukloni(odgovor.requestId));
    if (zapis == NULL) {
        statistika.neocekivanih++;
        return;
    }
    double trajanjeMs = static_cast<double>(sada.QuadPart - zapis->vremeSlanja) * 1000.0
                        / static_cast<double>(otkucajaUSekundi);
    const CvorStabla* cilj = konfiguracija->stablo.Nadji(zapis->ciljniId);
    free(zapis);

    unsigned int primljeno =
        statistika.potpunih + statistika.delimicnih + statistika.nepoznatCilj;
    if (primljeno == 0 || trajanjeMs < statistika.najkraceMs) {
        statistika.najkraceMs = trajanjeMs;
    }
    if (trajanjeMs > statistika.najduzeMs) {
        statistika.najduzeMs = trajanjeMs;
    }
    statistika.ukupnoMs += trajanjeMs;

    if (odgovor.status == StatusOdgovora::NepoznatCilj || cilj == NULL) {
        statistika.nepoznatCilj++;
    } else {
        if (odgovor.status == StatusOdgovora::Potpun) {
            statistika.potpunih++;
        } else {
            statistika.delimicnih++;
        }
        if (odgovor.ukupanZbir != OcekivaniZbir(konfiguracija->stablo, cilj, odgovor)) {
            statistika.pogresanZbir++;
        }
    }
    if (ispisuj) {
        IspisiOdgovor(konfiguracija->stablo, cilj, odgovor, trajanjeMs);
    }
    ReleaseSemaphore(slobodnaMesta, 1, NULL);
}
