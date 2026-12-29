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
    : konfiguracija(NULL), veza(), uToku(), statistika(), trajanja(NULL), brojTrajanja(0),
      kapacitetTrajanja(0), proveriSpisak(false), prviNeodgovoren(0), poslednjiNeodgovoren(0),
      poslednjiId(0), najviseUToku(0), ispisuj(false), otkucajaUSekundi(1), slobodnaMesta(NULL),
      vezaPrekinuta(NULL), kraj(NULL), nit(NULL) {
}

Klijent::~Klijent() {
    Zatvori();
    free(trajanja);
}

Status Klijent::PripremiMerenje(unsigned int brojZahteva) {
    if (nit != NULL || trajanja != NULL || brojZahteva == 0) {
        return Status::NeispravanParametar;
    }
    trajanja = static_cast<double*>(calloc(brojZahteva, sizeof(double)));
    if (trajanja == NULL) {
        return Status::NemaMemorije;
    }
    kapacitetTrajanja = brojZahteva;
    return Status::Ok;
}

void Klijent::OcekujNeodgovorene(uint32_t najmanjiId, uint32_t najveciId) {
    proveriSpisak = true;
    prviNeodgovoren = najmanjiId;
    poslednjiNeodgovoren = najveciId;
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

static int UporediTrajanja(const void* prvo, const void* drugo) {
    double a = *static_cast<const double*>(prvo);
    double b = *static_cast<const double*>(drugo);
    return a < b ? -1 : (a > b ? 1 : 0);
}

double Klijent::Percentil(unsigned int procenat) {
    if (brojTrajanja == 0) {
        return 0.0;
    }
    qsort(trajanja, brojTrajanja, sizeof(double), UporediTrajanja);
    // Redni broj od 1, zaokruzen navise.
    uint64_t redniBroj = (static_cast<uint64_t>(brojTrajanja) * procenat + 99) / 100;
    if (redniBroj == 0) {
        redniBroj = 1;
    } else if (redniBroj > brojTrajanja) {
        redniBroj = brojTrajanja;
    }
    return trajanja[redniBroj - 1];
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

/* Vraca true ako je cvor bas taj deo ili se nalazi ispod njega. */
static bool JeUDelu(const CvorStabla* cvor, const CvorStabla* deo) {
    while (cvor != NULL && cvor != deo) {
        cvor = cvor->roditelj;
    }
    return cvor != NULL;
}

/* Racuna koliki zbir dela treba da bude, na osnovu konfiguracije i spiska neodgovorenih. */
static uint64_t OcekivaniZbir(const Stablo& stablo, const CvorStabla* deo,
                              const Odgovor& odgovor) {
    uint64_t zbir = 0;
    for (unsigned int i = 0; i < deo->brojPotrosaca; i++) {
        zbir += deo->potrosaci[i]->podaci.potrosnja;
    }
    for (uint32_t i = 0; i < odgovor.brojNeodgovorenih; i++) {
        const CvorStabla* potrosac = stablo.Nadji(odgovor.neodgovoreni[i]);
        zbir -= JeUDelu(potrosac, deo) ? potrosac->podaci.potrosnja : 0;
    }
    return zbir;
}

/*
 * Proverava zbir svakog unutrasnjeg cvora od zadatog nanize. Deo koga nema u odgovoru vazi kao
 * 0 W, pa je to ispravno samo ako nijedan njegov potrosac nije odgovorio.
 * nadjeno  - povecava se za svaki deo koji postoji u odgovoru
 */
static bool IspravniDelovi(const Stablo& stablo, const CvorStabla* deo, const Odgovor& odgovor,
                           uint32_t* nadjeno) {
    if (deo->brojDece == 0) {
        return true;
    }
    uint64_t zbir = 0;
    uint32_t i = 0;
    while (i < odgovor.brojDelova && odgovor.delovi[i].id != deo->podaci.id) {
        i++;
    }
    if (i < odgovor.brojDelova) {
        zbir = odgovor.delovi[i].zbir;
        (*nadjeno)++;
    }
    if (zbir != OcekivaniZbir(stablo, deo, odgovor)) {
        return false;
    }
    for (unsigned int j = 0; j < deo->brojDece; j++) {
        if (!IspravniDelovi(stablo, deo->deca[j], odgovor, nadjeno)) {
            return false;
        }
    }
    return true;
}

/* Proverava ukupan zbir i zbirove svih delova. */
static bool IspravniZbirovi(const Stablo& stablo, const CvorStabla* cilj,
                            const Odgovor& odgovor) {
    uint32_t nadjeno = 0;
    return odgovor.ukupanZbir == OcekivaniZbir(stablo, cilj, odgovor)
           && IspravniDelovi(stablo, cilj, odgovor, &nadjeno)
           && nadjeno == odgovor.brojDelova; // nema nepoznatih ni ponovljenih delova
}

bool Klijent::IspravanSpisak(const CvorStabla* cilj, const Odgovor& odgovor) const {
    uint32_t ocekivano = 0;
    for (unsigned int i = 0; i < cilj->brojPotrosaca; i++) {
        uint32_t id = cilj->potrosaci[i]->podaci.id;
        if (id < prviNeodgovoren || id > poslednjiNeodgovoren) {
            continue;
        }
        ocekivano++;
        uint32_t j = 0;
        while (j < odgovor.brojNeodgovorenih && odgovor.neodgovoreni[j] != id) {
            j++;
        }
        if (j == odgovor.brojNeodgovorenih) {
            return false;
        }
    }
    // Svi ocekivani su u spisku, pa isti broj znaci da u njemu nema nikog drugog.
    StatusOdgovora status = ocekivano > 0 ? StatusOdgovora::Delimican : StatusOdgovora::Potpun;
    return odgovor.brojNeodgovorenih == ocekivano && odgovor.status == status;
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
    if (brojTrajanja < kapacitetTrajanja) {
        trajanja[brojTrajanja] = trajanjeMs;
        brojTrajanja++;
    }

    if (odgovor.status == StatusOdgovora::NepoznatCilj || cilj == NULL) {
        statistika.nepoznatCilj++;
    } else {
        if (odgovor.status == StatusOdgovora::Potpun) {
            statistika.potpunih++;
        } else {
            statistika.delimicnih++;
        }
        if (!IspravniZbirovi(konfiguracija->stablo, cilj, odgovor)) {
            statistika.pogresanZbir++;
        }
        if (proveriSpisak && !IspravanSpisak(cilj, odgovor)) {
            statistika.pogresanSpisak++;
        }
    }
    if (ispisuj) {
        IspisiOdgovor(konfiguracija->stablo, cilj, odgovor, trajanjeMs);
    }
    ReleaseSemaphore(slobodnaMesta, 1, NULL);
}
