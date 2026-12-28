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
    PROVERI(s.pogresanZbir == 0 && s.neocekivanih == 0);
    PROVERI(s.najkraceMs <= s.najduzeMs && s.najduzeMs >= 250);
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
    SOCKET veza = INVALID_SOCKET;
    Status status = PrihvatiVezu(koren, &veza);
    for (int i = 0; i < 500 && status == Status::Prazno; i++) {
        Sleep(10);
        status = PrihvatiVezu(koren, &veza);
    }
    ZAHTEVAJ(status == Status::Ok);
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
    PokreniTest("Klijent: dva klijenta istovremeno", TestDvaKlijenta);
    PokreniTest("Klijent: prekinuta veza sa korenom", TestKlijentuPrekinutaVeza);
    MrezaUgasi();
}
