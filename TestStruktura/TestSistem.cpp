#include "Testovi.h"

#include "Mreza.h"

#include <stdio.h>

#include "../Cvor/ServerCvora.h"
#include "../Cvor/VezeDece.h"
#include "Poruke.h"
#include "SkupSoketa.h"
#include "TestnoStablo.h"
#include "TestOkvir.h"
#include "Veza.h"

static const DWORD NAJDUZI_ODGOVOR_MS = 15000;

/* Povezuje se na cvor koji osluskuje na zadatom portu. */
static void PoveziSaCvorom(Veza* veza, uint16_t port) {
    SOCKET soket = INVALID_SOCKET;
    ZAHTEVAJ(PoveziSe("127.0.0.1", port, 5000, &soket) == Status::Ok);
    ZAHTEVAJ(veza->Preuzmi(soket) == Status::Ok);
}

/* Povezuje se sa korenom, kao Izvor. */
static void PoveziSaKorenom(Veza* veza) {
    PoveziSaCvorom(veza, Port(0));
}

/* Ceka da server primi zadati broj zahteva. */
static void SacekajPrijem(ServerCvora* server, LONG brojZahteva) {
    for (int i = 0; i < 5000 && server->Statistika().primljeno < brojZahteva; i++) {
        Sleep(1);
    }
    ZAHTEVAJ(server->Statistika().primljeno == brojZahteva);
}

/* Salje zahtev kao roditelj, koji zadaje preostalo vreme. Izvor umesto toga salje 0. */
static void PosaljiZahtev(Veza* veza, uint64_t requestId, uint32_t ciljniId,
                          uint32_t preostaloMs = 0) {
    Zahtev zahtev = { requestId, ciljniId, preostaloMs };
    uint8_t bafer[VELICINA_ZAHTEVA];
    UpisiZahtev(zahtev, bafer);
    ZAHTEVAJ(veza->Posalji(bafer, sizeof(bafer)) == Status::Ok);
}

/* Ceka jedan odgovor. Vraca false ako ne stigne na vreme ili je veza zatvorena. */
static bool PrimiOdgovor(Veza* veza, Odgovor* odgovor, DWORD cekanjeMs) {
    SkupSoketa skup;
    const uint8_t* podaci = NULL;
    uint32_t duzina = 0;
    ULONGLONG pocetak = GetTickCount64();
    Status status = veza->Primi(&podaci, &duzina);
    while (status == Status::Prazno && GetTickCount64() - pocetak < cekanjeMs) {
        skup.Isprazni();
        skup.DodajVezu(veza, true);
        skup.Cekaj(20);
        OdrzavajVezu(veza, skup);
        status = veza->Primi(&podaci, &duzina);
    }
    return status == Status::Ok && ProcitajOdgovor(podaci, duzina, odgovor) == Status::Ok;
}

/* Salje jedan zahtev i proverava status, zbir i broj neodgovorenih. */
static void ProveriZahtev(Veza* veza, uint32_t ciljniId, StatusOdgovora status, uint64_t zbir,
                          uint32_t brojNeodgovorenih) {
    static uint64_t sledeciId = 1000;
    sledeciId++;
    PosaljiZahtev(veza, sledeciId, ciljniId);
    Odgovor odgovor = {};
    ZAHTEVAJ(PrimiOdgovor(veza, &odgovor, NAJDUZI_ODGOVOR_MS));
    PROVERI(odgovor.requestId == sledeciId);
    PROVERI(odgovor.senderNodeId == 1);
    PROVERI(odgovor.status == status);
    PROVERI(odgovor.ukupanZbir == zbir);
    PROVERI(odgovor.brojNeodgovorenih == brojNeodgovorenih);
    OslobodiOdgovor(&odgovor);
}

static void TestPotpunRezultatStabla() {
    TestnoStablo stablo(2000, 200, PodesavanjaCvora());
    stablo.Pokreni();
    Veza izvor;
    PoveziSaKorenom(&izvor);

    ProveriZahtev(&izvor, 1, StatusOdgovora::Potpun, 520, 0);
    ProveriZahtev(&izvor, 2, StatusOdgovora::Potpun, 240, 0);
    ProveriZahtev(&izvor, 4, StatusOdgovora::Potpun, 280, 0);
    ProveriZahtev(&izvor, 13, StatusOdgovora::Potpun, 60, 0);
    ProveriZahtev(&izvor, 99, StatusOdgovora::NepoznatCilj, 0, 0);

    PosaljiZahtev(&izvor, 5, 1);
    Odgovor odgovor = {};
    ZAHTEVAJ(PrimiOdgovor(&izvor, &odgovor, NAJDUZI_ODGOVOR_MS));
    PROVERI(odgovor.brojDelova == 4);
    for (uint32_t i = 0; i < odgovor.brojDelova; i++) {
        const uint64_t ocekivano[5] = { 0, 520, 240, 280, 280 };
        ZAHTEVAJ(odgovor.delovi[i].id >= 1 && odgovor.delovi[i].id <= 4);
        PROVERI(odgovor.delovi[i].zbir == ocekivano[odgovor.delovi[i].id]);
    }
    OslobodiOdgovor(&odgovor);
}

/* Iskljucen i prespor potrosac ne sprecavaju delimican rezultat, ni rad ostalih. */
static void TestDelimicanRezultatStabla() {
    TestnoStablo stablo(400, 300, PodesavanjaCvora());
    ServerCvora* potrosaci = stablo.Server(POTROSACI_12_13);
    PROVERI(potrosaci->PodesiPotrosaca(12, 0, true) == Status::Ok);
    PROVERI(potrosaci->PodesiPotrosaca(13, 700, false) == Status::Ok);
    PROVERI(potrosaci->PodesiPotrosaca(10, 0, true) == Status::NijePronadjeno);
    stablo.Pokreni();
    Veza izvor;
    PoveziSaKorenom(&izvor);

    ProveriZahtev(&izvor, 1, StatusOdgovora::Delimican, 240, 2);
    ProveriZahtev(&izvor, 2, StatusOdgovora::Potpun, 240, 0);

    // Odgovor potrosaca 13 stize kada je zahtev vec zavrsen.
    ServerCvora* podregion = stablo.Server(PODREGION);
    for (int i = 0; i < 500 && podregion->Statistika().zakasnelih == 0; i++) {
        Sleep(10);
    }
    PROVERI(podregion->Statistika().zakasnelih == 1);
    PROVERI(podregion->Statistika().delimicnih == 1);
    ProveriZahtev(&izvor, 4, StatusOdgovora::Delimican, 0, 2);
}

/* Prekid veze zavrsava i zahtev koji je u toku, bez cekanja roka. */
static void TestPrekidVezeSaDecom() {
    TestnoStablo stablo(20000, 200, PodesavanjaCvora());
    PROVERI(stablo.Server(POTROSACI_12_13)->PodesiPotrosaca(12, 0, true) == Status::Ok);
    stablo.Pokreni();
    Veza izvor;
    PoveziSaKorenom(&izvor);

    PosaljiZahtev(&izvor, 1, 1);
    Odgovor odgovor = {};
    PROVERI(!PrimiOdgovor(&izvor, &odgovor, 300)); // ceka se potrosac 12
    ULONGLONG pocetak = GetTickCount64();
    stablo.Ugasi(POTROSACI_12_13);
    ZAHTEVAJ(PrimiOdgovor(&izvor, &odgovor, NAJDUZI_ODGOVOR_MS));
    PROVERI(odgovor.status == StatusOdgovora::Delimican && odgovor.ukupanZbir == 300);
    PROVERI(odgovor.brojNeodgovorenih == 1 && odgovor.neodgovoreni[0] == 12);
    OslobodiOdgovor(&odgovor);

    // Novi zahtevi se odmah zavrsavaju bez te dece, a isto vazi i za ceo medjucvor.
    ProveriZahtev(&izvor, 1, StatusOdgovora::Delimican, 240, 2);
    stablo.Ugasi(REGION_2);
    ProveriZahtev(&izvor, 1, StatusOdgovora::Delimican, 240, 2);
    ProveriZahtev(&izvor, 4, StatusOdgovora::Delimican, 0, 2);
    PROVERI(GetTickCount64() - pocetak < NAJDUZI_ODGOVOR_MS);
}

/* Cvor radi i kada jedno dete nije ni pokrenuto. */
static void TestNepokrenutoDete() {
    PodesavanjaCvora podesavanja;
    podesavanja.cekanjeDeceMs = 100;
    TestnoStablo stablo(2000, 200, podesavanja);
    stablo.Ugasi(REGION_1);
    stablo.Pokreni();
    Veza izvor;
    PoveziSaKorenom(&izvor);
    ProveriZahtev(&izvor, 1, StatusOdgovora::Delimican, 280, 2);
    ProveriZahtev(&izvor, 3, StatusOdgovora::Potpun, 280, 0);
}

/*
 * Dva Izvora salju zahteve sa istim brojevima, a red je premali da ih primi. Svaki zahtev mora
 * da dobije tacno jedan odgovor, sa svojim brojem i zbirom svog dela.
 */
static void TestPunRed() {
    const unsigned int BROJ_ZAHTEVA = 1000;
    PodesavanjaCvora podesavanja;
    podesavanja.kapacitetReda = 2;
    podesavanja.brojRadnika = 2;
    TestnoStablo stablo(20000, 1000, podesavanja);
    stablo.Pokreni();
    Veza izvori[2];
    const uint32_t deo[2] = { 2, 3 };
    const uint64_t zbir[2] = { 240, 280 };
    for (int i = 0; i < 2; i++) {
        PoveziSaKorenom(&izvori[i]);
    }
    for (unsigned int j = 0; j < BROJ_ZAHTEVA; j++) {
        for (int i = 0; i < 2; i++) {
            PosaljiZahtev(&izvori[i], j, deo[i]);
        }
    }

    for (int i = 0; i < 2; i++) {
        static bool stigao[BROJ_ZAHTEVA];
        ZeroMemory(stigao, sizeof(stigao));
        unsigned int ispravnih = 0;
        for (unsigned int j = 0; j < BROJ_ZAHTEVA; j++) {
            Odgovor odgovor = {};
            ZAHTEVAJ(PrimiOdgovor(&izvori[i], &odgovor, NAJDUZI_ODGOVOR_MS));
            if (odgovor.requestId < BROJ_ZAHTEVA && !stigao[odgovor.requestId]
                && odgovor.status == StatusOdgovora::Potpun && odgovor.ukupanZbir == zbir[i]) {
                stigao[odgovor.requestId] = true;
                ispravnih++;
            }
            OslobodiOdgovor(&odgovor);
        }
        PROVERI(ispravnih == BROJ_ZAHTEVA);
    }
    PROVERI(stablo.Server(KOREN)->Statistika().najveciRed <= 2);
}

/* Pri gasenju se zavrsavaju svi primljeni zahtevi i salju njihovi odgovori. */
static void TestGasenjeUzZahteveUToku() {
    const int BROJ_ZAHTEVA = 50;
    TestnoStablo stablo(5000, 200, PodesavanjaCvora());
    PROVERI(stablo.Server(POTROSACI_12_13)->PodesiPotrosaca(12, 500, false) == Status::Ok);
    stablo.Pokreni();
    Veza izvor;
    PoveziSaKorenom(&izvor);
    for (int i = 0; i < BROJ_ZAHTEVA; i++) {
        PosaljiZahtev(&izvor, static_cast<uint64_t>(i), 1);
    }
    ServerCvora* koren = stablo.Server(KOREN);
    SacekajPrijem(koren, BROJ_ZAHTEVA);
    koren->Zaustavi();
    PROVERI(koren->Statistika().potpunih == BROJ_ZAHTEVA);

    for (int i = 0; i < BROJ_ZAHTEVA; i++) {
        Odgovor odgovor = {};
        ZAHTEVAJ(PrimiOdgovor(&izvor, &odgovor, NAJDUZI_ODGOVOR_MS));
        PROVERI(odgovor.status == StatusOdgovora::Potpun && odgovor.ukupanZbir == 520);
        OslobodiOdgovor(&odgovor);
    }
}

static DWORD WINAPI NitZaustavi(LPVOID parametar) {
    static_cast<ServerCvora*>(parametar)->Zaustavi();
    return 0;
}

/*
 * Izvor ne cita odgovore dok se koren gasi, pa vecina bajtova ostaje u izlaznom baferu. Svi
 * odgovori nastaju odjednom, istekom roka, kada je mapa vec prazna. Nijedan ne sme da se izgubi.
 */
static void TestGasenjeUzSporIzvor() {
    const int BROJ_ZAHTEVA = 300;
    const uint32_t BROJ_POTROSACA = 5000;   // odgovor sa spiskom neodgovorenih ima oko 20 KB
    UzmiNovePortove();
    Konfiguracija konfiguracija;
    konfiguracija.cekanjeListaMs = 1500;
    konfiguracija.rezervaMs = 100;
    DodajCvor(&konfiguracija, 1, 0, Port(0), 0);
    DodajCvor(&konfiguracija, 2, 1, Port(1), 0);
    for (uint32_t i = 0; i < BROJ_POTROSACA; i++) {
        DodajCvor(&konfiguracija, 100 + i, 2, Port(2), 1);
    }
    ZAHTEVAJ(konfiguracija.stablo.Povezi(NULL) == Status::Ok);

    // Dete prihvata vezu, ali nikad ne odgovara.
    SOCKET nemoDete = INVALID_SOCKET;
    ZAHTEVAJ(NapraviOsluskivac("127.0.0.1", Port(1), &nemoDete) == Status::Ok);
    HANDLE prekid = CreateEvent(NULL, TRUE, FALSE, NULL);
    ZAHTEVAJ(prekid != NULL);
    {
        ServerCvora koren;
        ZAHTEVAJ(koren.Napravi(konfiguracija, 1, PodesavanjaCvora()) == Status::Ok);
        ZAHTEVAJ(koren.Pokreni(prekid) == Status::Ok);
        Veza izvor;
        PoveziSaKorenom(&izvor);
        for (int i = 0; i < BROJ_ZAHTEVA; i++) {
            PosaljiZahtev(&izvor, static_cast<uint64_t>(i), 1);
        }
        SacekajPrijem(&koren, BROJ_ZAHTEVA);

        HANDLE nit = CreateThread(NULL, 0, NitZaustavi, &koren, 0, NULL);
        ZAHTEVAJ(nit != NULL);
        for (int i = 0; i < 1000 && koren.Statistika().delimicnih < BROJ_ZAHTEVA; i++) {
            Sleep(10);
        }
        Sleep(300); // gasenje sada ceka samo da Izvor procita ostatak
        PROVERI(WaitForSingleObject(nit, 0) == WAIT_TIMEOUT);

        int primljeno = 0;
        Odgovor odgovor = {};
        while (primljeno < BROJ_ZAHTEVA && PrimiOdgovor(&izvor, &odgovor, NAJDUZI_ODGOVOR_MS)) {
            primljeno += odgovor.brojNeodgovorenih == BROJ_POTROSACA ? 1 : 0;
            OslobodiOdgovor(&odgovor);
        }
        PROVERI(primljeno == BROJ_ZAHTEVA);
        ZAHTEVAJ(WaitForSingleObject(nit, 30000) == WAIT_OBJECT_0);
        CloseHandle(nit);
    }
    CloseHandle(prekid);
    closesocket(nemoDete);
}

/*
 * Proces sa potrosacima pri gasenju salje odlozene odgovore koji stizu pre roka, a one koje
 * roditelj vise ne bi prihvatio odbacuje i ne ceka ih.
 */
static void TestGasenjePotrosaca() {
    TestnoStablo stablo(5000, 200, PodesavanjaCvora());
    ServerCvora* potrosaci = stablo.Server(POTROSACI_12_13);
    PROVERI(potrosaci->PodesiPotrosaca(12, 500, false) == Status::Ok);
    PROVERI(potrosaci->PodesiPotrosaca(13, 60000, false) == Status::Ok);
    stablo.Pokreni();
    Veza roditelj;
    PoveziSaCvorom(&roditelj, Port(5));
    PosaljiZahtev(&roditelj, 1, 12, 5000);
    PosaljiZahtev(&roditelj, 2, 12, 100);
    PosaljiZahtev(&roditelj, 3, 13, 5000);
    PosaljiZahtev(&roditelj, 4, 12, 5000);
    SacekajPrijem(potrosaci, 4);

    ULONGLONG pocetak = GetTickCount64();
    stablo.Ugasi(POTROSACI_12_13);
    PROVERI(GetTickCount64() - pocetak < 5000);

    // Odgovori sa istim vremenom slanja mogu da stignu u bilo kom redosledu.
    uint64_t zbirBrojeva = 0;
    Odgovor odgovor = {};
    for (int i = 0; i < 2; i++) {
        ZAHTEVAJ(PrimiOdgovor(&roditelj, &odgovor, NAJDUZI_ODGOVOR_MS));
        PROVERI(odgovor.senderNodeId == 12 && odgovor.ukupanZbir == 220);
        zbirBrojeva += odgovor.requestId;
    }
    PROVERI(zbirBrojeva == 1 + 4);
    PROVERI(!PrimiOdgovor(&roditelj, &odgovor, NAJDUZI_ODGOVOR_MS)); // veza je zatvorena
}

/*
 * Zadato vreme je granica za celo povezivanje, a ne za svaku vezu, i nedostupna deca ne smeju
 * da potrose vreme deteta koje je dostupno.
 */
static void TestRokPovezivanja() {
    const uint32_t BROJ_DECE = 9;
    UzmiNovePortove();
    Konfiguracija konfiguracija;
    DodajCvor(&konfiguracija, 1, 0, Port(0), 0);
    for (uint32_t i = 1; i <= BROJ_DECE; i++) {
        DodajCvor(&konfiguracija, 10 + i, 1, Port(static_cast<int>(i)), 1);
    }
    ZAHTEVAJ(konfiguracija.stablo.Povezi(NULL) == Status::Ok);
    SOCKET dostupno = INVALID_SOCKET;
    ZAHTEVAJ(NapraviOsluskivac("127.0.0.1", Port(static_cast<int>(BROJ_DECE)), &dostupno)
             == Status::Ok);
    HANDLE prekid = CreateEvent(NULL, TRUE, FALSE, NULL);
    ZAHTEVAJ(prekid != NULL);

    VezeDece veze;
    ZAHTEVAJ(veze.Napravi(konfiguracija.stablo.Koren()) == Status::Ok);
    ULONGLONG pocetak = GetTickCount64();
    PROVERI(veze.PoveziSve(900, prekid) == BROJ_DECE - 1);
    ULONGLONG trajanje = GetTickCount64() - pocetak;
    PROVERI(trajanje >= 850 && trajanje < 1500);
    PROVERI(veze.NaMestu(BROJ_DECE - 1) != NULL);

    // Dogadjaj za prekid zavrsava povezivanje odmah.
    SetEvent(prekid);
    pocetak = GetTickCount64();
    PROVERI(veze.PoveziSve(10000, prekid) == BROJ_DECE - 1);
    PROVERI(GetTickCount64() - pocetak < 2000);
    CloseHandle(prekid);
    closesocket(dostupno);
}

/*
 * Koren je nasilno prekinut, a zahtev koji je poslao jos traje u deci. Nov koren broji zahteve
 * ispocetka, pa njegov prvi zahtev ima isti broj kao stari, a trazi drugi deo. Mora da dobije
 * svoj, potpun rezultat.
 */
static void TestPonovoPokrenutKoren() {
    TestnoStablo stablo(5000, 200, PodesavanjaCvora());
    PROVERI(stablo.Server(POTROSACI_12_13)->PodesiPotrosaca(12, 2000, false) == Status::Ok);
    stablo.Ugasi(KOREN);
    stablo.Pokreni();
    ServerCvora* region = stablo.Server(REGION_2);
    ServerCvora* podregion = stablo.Server(PODREGION);

    // Stari koren glumi obicna veza, jer bi ServerCvora pri gasenju sacekao kraj zahteva.
    {
        Veza stariKoren;
        PoveziSaCvorom(&stariKoren, Port(2));
        PosaljiZahtev(&stariKoren, 1, 12, 5400);
        SacekajPrijem(podregion, 1);
    }

    HANDLE prekid = CreateEvent(NULL, TRUE, FALSE, NULL);
    ZAHTEVAJ(prekid != NULL);
    {
        ServerCvora noviKoren;
        ZAHTEVAJ(noviKoren.Napravi(stablo.Podaci(), 1, PodesavanjaCvora()) == Status::Ok);
        ZAHTEVAJ(noviKoren.Pokreni(prekid) == Status::Ok);
        Veza izvor;
        PoveziSaKorenom(&izvor);
        PosaljiZahtev(&izvor, 1, 3);
        SacekajPrijem(podregion, 2);
        PROVERI(region->Statistika().potpunih == 0); // stari zahtev jos traje

        Odgovor odgovor = {};
        ZAHTEVAJ(PrimiOdgovor(&izvor, &odgovor, NAJDUZI_ODGOVOR_MS));
        PROVERI(odgovor.requestId == 1);
        PROVERI(odgovor.status == StatusOdgovora::Potpun && odgovor.ukupanZbir == 280);
        OslobodiOdgovor(&odgovor);
    }
    CloseHandle(prekid);
}

/* Neispravna poruka zatvara samo vezu sa koje je stigla. */
static void TestNeispravnaPorukaIzvora() {
    TestnoStablo stablo(2000, 200, PodesavanjaCvora());
    stablo.Pokreni();
    Veza los;
    Veza dobar;
    PoveziSaKorenom(&los);
    PoveziSaKorenom(&dobar);

    uint8_t nepoznatTip[5] = { 0, 0, 0, 1, 9 };
    ZAHTEVAJ(los.Posalji(nepoznatTip, sizeof(nepoznatTip)) == Status::Ok);
    ULONGLONG pocetak = GetTickCount64();
    Odgovor odgovor = {};
    PROVERI(!PrimiOdgovor(&los, &odgovor, NAJDUZI_ODGOVOR_MS));
    PROVERI(GetTickCount64() - pocetak < NAJDUZI_ODGOVOR_MS); // zatvorena je, nije isteklo vreme
    ProveriZahtev(&dobar, 1, StatusOdgovora::Potpun, 520, 0);
}

void TestoviSistema() {
    ZAHTEVAJ(MrezaPokreni() == Status::Ok);
    PokreniTest("Sistem: potpun rezultat", TestPotpunRezultatStabla);
    PokreniTest("Sistem: iskljucen i usporen potrosac", TestDelimicanRezultatStabla);
    PokreniTest("Sistem: prekid veze sa decom", TestPrekidVezeSaDecom);
    PokreniTest("Sistem: nepokrenuto dete", TestNepokrenutoDete);
    PokreniTest("Sistem: pun red i dva Izvora", TestPunRed);
    PokreniTest("Sistem: gasenje uz zahteve u toku", TestGasenjeUzZahteveUToku);
    PokreniTest("Sistem: gasenje uz spor Izvor", TestGasenjeUzSporIzvor);
    PokreniTest("Sistem: gasenje usporenog potrosaca", TestGasenjePotrosaca);
    PokreniTest("Sistem: rok za povezivanje sa decom", TestRokPovezivanja);
    PokreniTest("Sistem: ponovo pokrenut koren", TestPonovoPokrenutKoren);
    PokreniTest("Sistem: neispravna poruka Izvora", TestNeispravnaPorukaIzvora);
    MrezaUgasi();
}
