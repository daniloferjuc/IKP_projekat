#include "Testovi.h"

#include "Mreza.h"

#include <stdlib.h>
#include <string.h>

#include "Poruke.h"
#include "TestOkvir.h"
#include "Veza.h"

static const DWORD NAJDUZE_CEKANJE_MS = 30000;

/* Pravi dva medjusobno povezana soketa preko lokalne adrese. */
static void NapraviPar(SOCKET* prvi, SOCKET* drugi) {
    SOCKET osluskivac = INVALID_SOCKET;
    ZAHTEVAJ(NapraviOsluskivac("127.0.0.1", 0, &osluskivac) == Status::Ok);

    sockaddr_in adresa;
    int velicina = sizeof(adresa);
    ZAHTEVAJ(getsockname(osluskivac, reinterpret_cast<sockaddr*>(&adresa), &velicina) == 0);
    ZAHTEVAJ(PoveziSe("127.0.0.1", ntohs(adresa.sin_port), 5000, prvi) == Status::Ok);

    Status status = PrihvatiVezu(osluskivac, drugi);
    for (int i = 0; i < 500 && status == Status::Prazno; i++) {
        Sleep(10);
        status = PrihvatiVezu(osluskivac, drugi);
    }
    ZAHTEVAJ(status == Status::Ok);
    closesocket(osluskivac);

    // Da i bajtovi poslati bez klase Veza odlaze odmah.
    BOOL bezOdlaganja = TRUE;
    setsockopt(*prvi, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&bezOdlaganja),
               sizeof(bezOdlaganja));
}

/* Ceka da na soketu ima podataka za citanje. Vraca false ako istekne vreme. */
static bool SacekajCitanje(SOCKET soket, long cekanjeMs) {
    fd_set zaCitanje;
    FD_ZERO(&zaCitanje);
    FD_SET(soket, &zaCitanje);
    timeval vreme = { cekanjeMs / 1000, (cekanjeMs % 1000) * 1000 };
    return select(0, &zaCitanje, NULL, NULL, &vreme) == 1;
}

/* Ceka celu poruku ili gresku, kao sto to radi nit-vlasnik. */
static Status PrimiUzCekanje(Veza* veza, const uint8_t** podaci, uint32_t* duzina) {
    Status status = veza->Primi(podaci, duzina);
    while (status == Status::Prazno && SacekajCitanje(veza->Soket(), 5000)) {
        status = veza->Primi(podaci, duzina);
    }
    return status;
}

/* Salje bajtove direktno preko soketa, bez klase Veza. */
static bool PosaljiSirovo(SOCKET soket, const uint8_t* podaci, uint32_t duzina) {
    return send(soket, reinterpret_cast<const char*>(podaci), static_cast<int>(duzina), 0)
           == static_cast<int>(duzina);
}

static void TestZahtevIOdgovor() {
    SOCKET soketi[2];
    NapraviPar(&soketi[0], &soketi[1]);
    Veza prva;
    Veza druga;
    ZAHTEVAJ(prva.Preuzmi(soketi[0]) == Status::Ok);
    ZAHTEVAJ(druga.Preuzmi(soketi[1]) == Status::Ok);

    const uint8_t* podaci = NULL;
    uint32_t duzina = 0;
    PROVERI(druga.Primi(&podaci, &duzina) == Status::Prazno);

    Saobracaj pre = UkupanSaobracaj();
    Zahtev zahtev = { 42, 3, 2400 };
    uint8_t bafer[VELICINA_ZAHTEVA];
    UpisiZahtev(zahtev, bafer);
    PROVERI(prva.Posalji(bafer, sizeof(bafer)) == Status::Ok);
    PROVERI(!prva.CekaSlanje());

    Zahtev primljen = {};
    ZAHTEVAJ(PrimiUzCekanje(&druga, &podaci, &duzina) == Status::Ok);
    PROVERI(ProcitajZahtev(podaci, duzina, &primljen) == Status::Ok);
    PROVERI(primljen.requestId == 42 && primljen.ciljniId == 3 && primljen.preostaloMs == 2400);

    // Ista veza radi i u drugom smeru.
    Odgovor odgovor = { 42, 3, StatusOdgovora::Potpun, 280, 0, 0, NULL, NULL };
    uint8_t baferOdgovora[34];
    Odgovor primljenOdgovor = {};
    PROVERI(UpisiOdgovor(odgovor, baferOdgovora, sizeof(baferOdgovora)) == Status::Ok);
    PROVERI(druga.Posalji(baferOdgovora, sizeof(baferOdgovora)) == Status::Ok);
    ZAHTEVAJ(PrimiUzCekanje(&prva, &podaci, &duzina) == Status::Ok);
    PROVERI(ProcitajOdgovor(podaci, duzina, &primljenOdgovor) == Status::Ok);
    PROVERI(primljenOdgovor.ukupanZbir == 280);
    OslobodiOdgovor(&primljenOdgovor);

    Saobracaj posle = UkupanSaobracaj();
    PROVERI(posle.poslato - pre.poslato == sizeof(bafer) + sizeof(baferOdgovora));
    PROVERI(posle.primljeno - pre.primljeno == sizeof(bafer) + sizeof(baferOdgovora));
}

/* Poruka koja stize bajt po bajt ne sme da blokira niti da se izgubi. */
static void TestNepotpunPrijem() {
    SOCKET soketi[2];
    NapraviPar(&soketi[0], &soketi[1]);
    Veza veza;
    ZAHTEVAJ(veza.Preuzmi(soketi[1]) == Status::Ok);

    Zahtev zahtev = { 7, 8, 9 };
    uint8_t bafer[VELICINA_ZAHTEVA];
    UpisiZahtev(zahtev, bafer);

    const uint8_t* podaci = NULL;
    uint32_t duzina = 0;
    for (uint32_t i = 0; i < sizeof(bafer) - 1; i++) {
        PROVERI(PosaljiSirovo(soketi[0], &bafer[i], 1));
        PROVERI(SacekajCitanje(veza.Soket(), 5000));
        PROVERI(veza.Primi(&podaci, &duzina) == Status::Prazno);
        PROVERI(!veza.ImaCeluPoruku());
    }
    PROVERI(PosaljiSirovo(soketi[0], &bafer[sizeof(bafer) - 1], 1));
    ZAHTEVAJ(PrimiUzCekanje(&veza, &podaci, &duzina) == Status::Ok);
    PROVERI(duzina == 17 && memcmp(podaci, bafer + VELICINA_POLJA_DUZINA, 17) == 0);
    closesocket(soketi[0]);
}

/* Dve i po poruke stizu u jednom slanju. */
static void TestVisePorukaOdjednom() {
    SOCKET soketi[2];
    NapraviPar(&soketi[0], &soketi[1]);
    Veza veza;
    ZAHTEVAJ(veza.Preuzmi(soketi[1]) == Status::Ok);

    uint8_t bafer[3 * VELICINA_ZAHTEVA];
    for (uint32_t i = 0; i < 3; i++) {
        Zahtev zahtev = { i + 1, 1, 1 };
        UpisiZahtev(zahtev, bafer + i * VELICINA_ZAHTEVA);
    }
    PROVERI(PosaljiSirovo(soketi[0], bafer, 2 * VELICINA_ZAHTEVA + 10));

    const uint8_t* podaci = NULL;
    uint32_t duzina = 0;
    Zahtev primljen = {};
    ZAHTEVAJ(PrimiUzCekanje(&veza, &podaci, &duzina) == Status::Ok);
    PROVERI(ProcitajZahtev(podaci, duzina, &primljen) == Status::Ok && primljen.requestId == 1);
    ZAHTEVAJ(PrimiUzCekanje(&veza, &podaci, &duzina) == Status::Ok);
    PROVERI(ProcitajZahtev(podaci, duzina, &primljen) == Status::Ok && primljen.requestId == 2);
    PROVERI(!veza.ImaCeluPoruku());
    PROVERI(veza.Primi(&podaci, &duzina) == Status::Prazno);

    PROVERI(PosaljiSirovo(soketi[0], bafer + 2 * VELICINA_ZAHTEVA + 10, VELICINA_ZAHTEVA - 10));
    ZAHTEVAJ(PrimiUzCekanje(&veza, &podaci, &duzina) == Status::Ok);
    PROVERI(ProcitajZahtev(podaci, duzina, &primljen) == Status::Ok && primljen.requestId == 3);
    closesocket(soketi[0]);
}

static void TestNeispravnaDuzina() {
    const uint8_t duzine[2][4] = { { 0, 0, 0, 0 }, { 0x00, 0x10, 0x00, 0x01 } }; // 0 i 1 MiB + 1
    for (int i = 0; i < 2; i++) {
        SOCKET soketi[2];
        NapraviPar(&soketi[0], &soketi[1]);
        Veza veza;
        ZAHTEVAJ(veza.Preuzmi(soketi[1]) == Status::Ok);
        const uint8_t* podaci = NULL;
        uint32_t duzina = 0;
        PROVERI(PosaljiSirovo(soketi[0], duzine[i], 4));
        PROVERI(PrimiUzCekanje(&veza, &podaci, &duzina) == Status::NeispravanFormat);
        PROVERI(!veza.ImaCeluPoruku());
        closesocket(soketi[0]);
    }
}

static void TestZatvaranje() {
    SOCKET soketi[2];
    NapraviPar(&soketi[0], &soketi[1]);
    Veza prva;
    Veza druga;
    ZAHTEVAJ(prva.Preuzmi(soketi[0]) == Status::Ok);
    ZAHTEVAJ(druga.Preuzmi(soketi[1]) == Status::Ok);
    PROVERI(prva.Preuzmi(soketi[1]) == Status::NeispravanParametar);

    const uint8_t* podaci = NULL;
    uint32_t duzina = 0;
    uint8_t bajt = 1;

    // Prekid iz druge niti ne zatvara soket, ali veza vise ne radi.
    prva.Prekini();
    PROVERI(prva.JePrekinuta());
    PROVERI(prva.Soket() != INVALID_SOCKET);
    PROVERI(prva.Primi(&podaci, &duzina) == Status::Zatvoreno);
    PROVERI(prva.Posalji(&bajt, 1) == Status::Zatvoreno);
    PROVERI(prva.PosaljiOstatak() == Status::Zatvoreno);
    PROVERI(PrimiUzCekanje(&druga, &podaci, &duzina) == Status::Zatvoreno);

    prva.Zatvori();
    prva.Zatvori();
    PROVERI(prva.Soket() == INVALID_SOCKET);
    PROVERI(prva.Primi(&podaci, &duzina) == Status::Zatvoreno);
    PROVERI(prva.Posalji(&bajt, 1) == Status::Zatvoreno);

    // Isti objekat moze da preuzme novu vezu.
    NapraviPar(&soketi[0], &soketi[1]);
    PROVERI(prva.Preuzmi(soketi[0]) == Status::Ok);
    PROVERI(!prva.JePrekinuta());
    PROVERI(prva.Primi(&podaci, &duzina) == Status::Prazno);
    closesocket(soketi[1]);
}

static const uint32_t VELICINA_VELIKE = 64 * 1024;

/* Popunjava poruku od VELICINA_VELIKE bajtova: duzina, zatim niz istih rednih brojeva. */
static void PopuniVeliku(uint8_t* poruka, uint8_t oznaka) {
    uint32_t duzina = htonl(VELICINA_VELIKE - VELICINA_POLJA_DUZINA);
    memcpy(poruka, &duzina, sizeof(duzina));
    memset(poruka + VELICINA_POLJA_DUZINA, oznaka, VELICINA_VELIKE - VELICINA_POLJA_DUZINA);
}

/* Vraca true ako su svi bajtovi poruke jednaki prvom. */
static bool SviIsti(const uint8_t* podaci, uint32_t duzina) {
    return duzina == VELICINA_VELIKE - VELICINA_POLJA_DUZINA
           && memcmp(podaci, podaci + 1, duzina - 1) == 0;
}

/* Druga strana ne cita: Posalji ne sme da ceka, a posle citanja mora da stigne sve, redom. */
static void TestSporaStrana() {
    const uint32_t BROJ_PORUKA = 160; // 10 MiB, vise nego sto staje u sistemske bafere
    SOCKET soketi[2];
    NapraviPar(&soketi[0], &soketi[1]);
    // Manji sistemski baferi, da se izlazni bafer sigurno koristi.
    int velicina = 64 * 1024;
    setsockopt(soketi[0], SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&velicina),
               sizeof(velicina));
    Veza posiljalac;
    Veza primalac;
    ZAHTEVAJ(posiljalac.Preuzmi(soketi[0]) == Status::Ok);
    ZAHTEVAJ(primalac.Preuzmi(soketi[1]) == Status::Ok);

    uint8_t* poruka = static_cast<uint8_t*>(malloc(VELICINA_VELIKE));
    ZAHTEVAJ(poruka != NULL);
    bool ispravno = true;
    for (uint32_t i = 0; i < BROJ_PORUKA; i++) {
        PopuniVeliku(poruka, static_cast<uint8_t>(i));
        if (posiljalac.Posalji(poruka, VELICINA_VELIKE) != Status::Ok) {
            ispravno = false;
        }
    }
    free(poruka);
    PROVERI(ispravno);
    PROVERI(posiljalac.CekaSlanje());
    PROVERI(!posiljalac.SlanjeZastalo(60000));
    Sleep(150);
    PROVERI(posiljalac.SlanjeZastalo(50));

    uint32_t primljeno = 0;
    ULONGLONG pocetak = GetTickCount64();
    while (primljeno < BROJ_PORUKA && GetTickCount64() - pocetak < NAJDUZE_CEKANJE_MS) {
        PROVERI(posiljalac.PosaljiOstatak() == Status::Ok);
        const uint8_t* podaci = NULL;
        uint32_t duzina = 0;
        Status status = primalac.Primi(&podaci, &duzina);
        while (status == Status::Ok) {
            if (!SviIsti(podaci, duzina) || podaci[0] != static_cast<uint8_t>(primljeno)) {
                ispravno = false;
            }
            primljeno++;
            status = primalac.Primi(&podaci, &duzina);
        }
        ZAHTEVAJ(status == Status::Prazno);
    }
    PROVERI(ispravno);
    PROVERI(primljeno == BROJ_PORUKA);
    PROVERI(!posiljalac.CekaSlanje());
    PROVERI(!posiljalac.SlanjeZastalo(0));
}

/* Kada se izlazni bafer prepuni, prekida se samo ta veza. */
static void TestPrepunjenIzlazniBafer() {
    SOCKET soketi[2];
    NapraviPar(&soketi[0], &soketi[1]);
    Veza veza;
    ZAHTEVAJ(veza.Preuzmi(soketi[0]) == Status::Ok);

    uint8_t* poruka = static_cast<uint8_t*>(malloc(VELICINA_VELIKE));
    ZAHTEVAJ(poruka != NULL);
    PopuniVeliku(poruka, 1);
    Status status = Status::Ok;
    uint32_t poslato = 0;
    while (status == Status::Ok && poslato < 10 * (NAJVECI_IZLAZNI_BAFER / VELICINA_VELIKE)) {
        status = veza.Posalji(poruka, VELICINA_VELIKE);
        poslato++;
    }
    free(poruka);
    PROVERI(status == Status::Puno);
    PROVERI(poslato > NAJVECI_IZLAZNI_BAFER / VELICINA_VELIKE);
    PROVERI(veza.JePrekinuta());
    PROVERI(!veza.CekaSlanje());
    closesocket(soketi[1]);
}

static const DWORD BROJ_NITI = 4;
static const uint32_t PORUKA_PO_NITI = 5000;

/* Zajednicki podaci za test slanja iz vise niti. */
struct PodaciTestaVeze {
    Veza posiljalac;
    volatile LONG sledecaNit;
    volatile LONG greske;
};

static DWORD WINAPI NitSlanje(LPVOID param) {
    PodaciTestaVeze* podaci = static_cast<PodaciTestaVeze*>(param);
    uint32_t nit = static_cast<uint32_t>(InterlockedIncrement(&podaci->sledecaNit) - 1);
    uint8_t bafer[VELICINA_ZAHTEVA];
    for (uint32_t i = 0; i < PORUKA_PO_NITI; i++) {
        Zahtev zahtev = { i, nit, ~i };
        UpisiZahtev(zahtev, bafer);
        if (podaci->posiljalac.Posalji(bafer, sizeof(bafer)) != Status::Ok) {
            InterlockedIncrement(&podaci->greske);
        }
    }
    return 0;
}

/* Poruke iz razlicitih niti se ne smeju mesati, a poruke iste niti moraju da stignu redom. */
static void TestSlanjeIzViseNiti() {
    SOCKET soketi[2];
    NapraviPar(&soketi[0], &soketi[1]);
    PodaciTestaVeze* podaci = new PodaciTestaVeze();
    Veza primalac;
    ZAHTEVAJ(podaci->posiljalac.Preuzmi(soketi[0]) == Status::Ok);
    ZAHTEVAJ(primalac.Preuzmi(soketi[1]) == Status::Ok);

    HANDLE niti[BROJ_NITI];
    for (DWORD i = 0; i < BROJ_NITI; i++) {
        niti[i] = CreateThread(NULL, 0, NitSlanje, podaci, 0, NULL);
        ZAHTEVAJ(niti[i] != NULL);
    }

    uint32_t sledeciPoNiti[BROJ_NITI] = {};
    uint32_t primljeno = 0;
    bool ispravno = true;
    ULONGLONG pocetak = GetTickCount64();
    while (primljeno < BROJ_NITI * PORUKA_PO_NITI
           && GetTickCount64() - pocetak < NAJDUZE_CEKANJE_MS) {
        podaci->posiljalac.PosaljiOstatak();
        const uint8_t* telo = NULL;
        uint32_t duzina = 0;
        Status status = primalac.Primi(&telo, &duzina);
        while (status == Status::Ok) {
            Zahtev zahtev = {};
            if (ProcitajZahtev(telo, duzina, &zahtev) != Status::Ok || zahtev.ciljniId >= BROJ_NITI
                || zahtev.requestId != sledeciPoNiti[zahtev.ciljniId]
                || zahtev.preostaloMs != ~static_cast<uint32_t>(zahtev.requestId)) {
                ispravno = false;
            } else {
                sledeciPoNiti[zahtev.ciljniId]++;
            }
            primljeno++;
            status = primalac.Primi(&telo, &duzina);
        }
        ZAHTEVAJ(status == Status::Prazno);
        SacekajCitanje(primalac.Soket(), 1);
    }

    ZAHTEVAJ(WaitForMultipleObjects(BROJ_NITI, niti, TRUE, NAJDUZE_CEKANJE_MS)
             < WAIT_OBJECT_0 + BROJ_NITI);
    PROVERI(ispravno);
    PROVERI(primljeno == BROJ_NITI * PORUKA_PO_NITI);
    PROVERI(podaci->greske == 0);
    for (DWORD i = 0; i < BROJ_NITI; i++) {
        CloseHandle(niti[i]);
    }
    delete podaci;
}

static void TestPovezivanje() {
    SOCKET osluskivac = INVALID_SOCKET;
    SOCKET drugiOsluskivac = INVALID_SOCKET;
    SOCKET soket = INVALID_SOCKET;
    PROVERI(NapraviOsluskivac("nije adresa", 0, &osluskivac) == Status::NeispravanParametar);
    PROVERI(PoveziSe("127.0.0.1", 0, 100, &soket) == Status::NeispravanParametar);
    PROVERI(PoveziSe(NULL, 5000, 100, &soket) == Status::NeispravanParametar);

    ZAHTEVAJ(NapraviOsluskivac("127.0.0.1", 0, &osluskivac) == Status::Ok);
    PROVERI(PrihvatiVezu(osluskivac, &soket) == Status::Prazno);

    // Zauzet port ne moze ponovo da se koristi.
    sockaddr_in adresa;
    int velicina = sizeof(adresa);
    ZAHTEVAJ(getsockname(osluskivac, reinterpret_cast<sockaddr*>(&adresa), &velicina) == 0);
    uint16_t port = ntohs(adresa.sin_port);
    PROVERI(NapraviOsluskivac("127.0.0.1", port, &drugiOsluskivac) == Status::GreskaMreze);

    // Kada niko ne osluskuje, povezivanje mora da se zavrsi u zadatom vremenu.
    closesocket(osluskivac);
    ULONGLONG pocetak = GetTickCount64();
    PROVERI(PoveziSe("127.0.0.1", port, 300, &soket) == Status::GreskaMreze);
    PROVERI(soket == INVALID_SOCKET);
    PROVERI(GetTickCount64() - pocetak < 5000);
}

void TestoviVeze() {
    ZAHTEVAJ(MrezaPokreni() == Status::Ok);
    PokreniTest("Veza: zahtev i odgovor", TestZahtevIOdgovor);
    PokreniTest("Veza: poruka stize bajt po bajt", TestNepotpunPrijem);
    PokreniTest("Veza: vise poruka odjednom", TestVisePorukaOdjednom);
    PokreniTest("Veza: neispravna duzina", TestNeispravnaDuzina);
    PokreniTest("Veza: prekid i zatvaranje", TestZatvaranje);
    PokreniTest("Veza: druga strana ne cita", TestSporaStrana);
    PokreniTest("Veza: prepunjen izlazni bafer", TestPrepunjenIzlazniBafer);
    PokreniTest("Veza: slanje iz 4 niti", TestSlanjeIzViseNiti);
    PokreniTest("Veza: osluskivanje i povezivanje", TestPovezivanje);
    MrezaUgasi();
}
