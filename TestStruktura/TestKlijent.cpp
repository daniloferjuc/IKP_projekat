#include "Testovi.h"

#include "Mreza.h"

#include "../Izvor/Klijent.h"
#include "TestnoStablo.h"
#include "TestOkvir.h"

/* Testovi klase Klijent, koju koristi aplikacija Izvor, sa pravim cvorovima. */

static void TestKlijentSvihIshoda() {
    TestnoStablo stablo(300, 200, PodesavanjaCvora());
    PROVERI(stablo.Server(POTROSACI_12_13)->PodesiPotrosaca(13, 0, true) == Status::Ok);
    stablo.Pokreni();
    Klijent klijent;
    PROVERI(klijent.PripremiMerenje(6) == Status::Ok);
    klijent.OcekujNeodgovorene(13, 13);
    ZAHTEVAJ(klijent.Povezi(stablo.Podaci(), 2, false) == Status::Ok);
    const uint32_t ciljevi[6] = { 1, 2, 4, 10, 12, 99 };
    for (int i = 0; i < 6; i++) {
        PROVERI(klijent.Posalji(ciljevi[i]) == Status::Ok);
    }
    PROVERI(klijent.SacekajSve() == Status::Ok);
    klijent.Zatvori();

    const StatistikaKlijenta& s = klijent.Statistika();
    PROVERI(s.poslato == 6);
    PROVERI(s.potpunih == 3 && s.delimicnih == 2 && s.nepoznatCilj == 1);
    PROVERI(s.pogresanZbir == 0 && s.pogresanSpisak == 0 && s.neocekivanih == 0);
    PROVERI(s.najkraceMs <= s.najduzeMs && s.najduzeMs >= 250);

    // Od 6 trajanja p95 je najduze, a p1 najkrace.
    PROVERI(klijent.Percentil(95) == s.najduzeMs && klijent.Percentil(1) == s.najkraceMs);
    PROVERI(klijent.Percentil(50) >= s.najkraceMs && klijent.Percentil(50) < 250);
}

/* Prihvata vezu klijenta, uz cekanje od najvise 5 sekundi. */
static SOCKET PrihvatiKlijenta(SOCKET osluskivac) {
    SOCKET veza = INVALID_SOCKET;
    Status status = PrihvatiVezu(osluskivac, &veza);
    for (int i = 0; i < 500 && status == Status::Prazno; i++) {
        Sleep(10);
        status = PrihvatiVezu(osluskivac, &veza);
    }
    ZAHTEVAJ(status == Status::Ok);
    return veza;
}

/* Lazni koren salje namerno pogresne odgovore, a klijent mora da primeti svaku gresku. */
static void TestKlijentPogresnihOdgovora() {
    UzmiNovePortove();
    Konfiguracija konfiguracija;
    konfiguracija.cekanjeListaMs = 1000;
    konfiguracija.rezervaMs = 200;
    DodajCvor(&konfiguracija, 1, 0, Port(0), 0);
    DodajCvor(&konfiguracija, 2, 1, Port(1), 0);
    DodajCvor(&konfiguracija, 3, 1, Port(2), 0);
    DodajCvor(&konfiguracija, 10, 2, Port(3), 100);
    DodajCvor(&konfiguracija, 11, 2, Port(3), 50);
    DodajCvor(&konfiguracija, 12, 3, Port(3), 20);
    ZAHTEVAJ(konfiguracija.stablo.Povezi(NULL) == Status::Ok);
    SOCKET osluskivac = INVALID_SOCKET;
    ZAHTEVAJ(NapraviOsluskivac("127.0.0.1", Port(0), &osluskivac) == Status::Ok);

    Klijent klijent;
    klijent.OcekujNeodgovorene(11, 11);
    ZAHTEVAJ(klijent.Povezi(konfiguracija, 6, false) == Status::Ok);
    Veza veza;
    ZAHTEVAJ(veza.Preuzmi(PrihvatiKlijenta(osluskivac)) == Status::Ok);

    DeoRezultata ispravni[3] = { { 1, 120 }, { 2, 100 }, { 3, 20 } };
    DeoRezultata zamenjeni[3] = { { 1, 120 }, { 2, 20 }, { 3, 100 } };
    DeoRezultata ponovljen[4] = { { 1, 120 }, { 2, 100 }, { 3, 20 }, { 3, 20 } };
    DeoRezultata bezDvanaestog[3] = { { 1, 100 }, { 2, 100 }, { 3, 0 } };
    DeoRezultata svi[3] = { { 1, 170 }, { 2, 150 }, { 3, 20 } };
    uint32_t jedanaesti[1] = { 11 };
    uint32_t dvaPotrosaca[2] = { 11, 12 };
    const StatusOdgovora delimican = StatusOdgovora::Delimican;
    const Odgovor odgovori[6] = {
        { 1, 1, delimican, 120, 3, 1, ispravni, jedanaesti },
        { 2, 1, delimican, 120, 3, 1, zamenjeni, jedanaesti },      // tacan samo ukupan zbir
        { 3, 1, delimican, 120, 2, 1, ispravni, jedanaesti },       // nedostaje deo 3
        { 4, 1, delimican, 120, 4, 1, ponovljen, jedanaesti },
        { 5, 1, delimican, 100, 3, 2, bezDvanaestog, dvaPotrosaca }, // visak u spisku
        { 6, 1, StatusOdgovora::Potpun, 170, 3, 0, svi, NULL }      // manjak u spisku
    };
    for (int i = 0; i < 6; i++) {
        uint8_t bafer[128];
        PROVERI(klijent.Posalji(1) == Status::Ok);
        PROVERI(UpisiOdgovor(odgovori[i], bafer, sizeof(bafer)) == Status::Ok);
        PROVERI(veza.Posalji(bafer, VelicinaOdgovora(odgovori[i])) == Status::Ok);
    }
    PROVERI(klijent.SacekajSve() == Status::Ok);
    klijent.Zatvori();
    closesocket(osluskivac);

    const StatistikaKlijenta& s = klijent.Statistika();
    PROVERI(s.delimicnih == 5 && s.potpunih == 1 && s.neocekivanih == 0);
    PROVERI(s.pogresanZbir == 3);
    PROVERI(s.pogresanSpisak == 2);
}

/* Dva klijenta istovremeno salju mnogo zahteva; svaki dobija samo svoje odgovore. */
static DWORD WINAPI NitKlijenta(LPVOID parametar) {
    Klijent* klijent = static_cast<Klijent*>(parametar);
    const uint32_t ciljevi[4] = { 1, 2, 3, 13 };
    for (int i = 0; i < 500; i++) {
        if (klijent->Posalji(ciljevi[i % 4]) != Status::Ok) {
            return 1;
        }
    }
    return klijent->SacekajSve() == Status::Ok ? 0 : 1;
}

static void TestDvaKlijenta() {
    TestnoStablo stablo(20000, 1000, PodesavanjaCvora());
    stablo.Pokreni();
    Klijent klijenti[2];
    HANDLE niti[2];
    for (int i = 0; i < 2; i++) {
        ZAHTEVAJ(klijenti[i].Povezi(stablo.Podaci(), 50, false) == Status::Ok);
        niti[i] = CreateThread(NULL, 0, NitKlijenta, &klijenti[i], 0, NULL);
        ZAHTEVAJ(niti[i] != NULL);
    }
    for (int i = 0; i < 2; i++) {
        DWORD izlazniKod = 1;
        ZAHTEVAJ(WaitForSingleObject(niti[i], 60000) == WAIT_OBJECT_0);
        PROVERI(GetExitCodeThread(niti[i], &izlazniKod) && izlazniKod == 0);
        CloseHandle(niti[i]);
        klijenti[i].Zatvori();
        const StatistikaKlijenta& s = klijenti[i].Statistika();
        PROVERI(s.potpunih == 500 && s.delimicnih == 0);
        PROVERI(s.pogresanZbir == 0 && s.neocekivanih == 0);
    }
}

/* Kada koren prekine vezu, klijent ne ceka istek vremena, a neodgovoren zahtev se oslobadja. */
static void TestKlijentuPrekinutaVeza() {
    UzmiNovePortove();
    Konfiguracija konfiguracija;
    konfiguracija.cekanjeListaMs = 20000;
    konfiguracija.rezervaMs = 200;
    DodajCvor(&konfiguracija, 1, 0, Port(0), 0);
    DodajCvor(&konfiguracija, 2, 1, Port(1), 10);
    ZAHTEVAJ(konfiguracija.stablo.Povezi(NULL) == Status::Ok);
    SOCKET koren = INVALID_SOCKET;
    ZAHTEVAJ(NapraviOsluskivac("127.0.0.1", Port(0), &koren) == Status::Ok);

    Klijent klijent;
    ZAHTEVAJ(klijent.Povezi(konfiguracija, 1, false) == Status::Ok);
    PROVERI(klijent.Posalji(1) == Status::Ok);
    SOCKET veza = PrihvatiKlijenta(koren);
    ULONGLONG pocetak = GetTickCount64();
    closesocket(veza);
    PROVERI(klijent.SacekajSve() == Status::Zatvoreno);
    PROVERI(klijent.Posalji(1) == Status::Zatvoreno);
    PROVERI(GetTickCount64() - pocetak < 5000);
    closesocket(koren);
}

void TestoviKlijenta() {
    ZAHTEVAJ(MrezaPokreni() == Status::Ok);
    PokreniTest("Klijent: potpun, delimican i nepoznat cilj", TestKlijentSvihIshoda);
    PokreniTest("Klijent: pogresni odgovori korena", TestKlijentPogresnihOdgovora);
    PokreniTest("Klijent: dva klijenta istovremeno", TestDvaKlijenta);
    PokreniTest("Klijent: prekinuta veza sa korenom", TestKlijentuPrekinutaVeza);
    MrezaUgasi();
}
