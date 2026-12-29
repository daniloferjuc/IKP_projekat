#ifdef _DEBUG
#define _CRTDBG_MAP_ALLOC
#include <stdlib.h>
#include <crtdbg.h>
#endif

#include <winsock2.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "Ispis.h"
#include "Klijent.h"
#include "Konfiguracija.h"
#include "Mreza.h"
#include "Veza.h"

static const uint32_t NAJVISE_ZAHTEVA = 10000000;
static const uint32_t NAJVISE_U_TOKU = 100000;
static const uint32_t PODRAZUMEVANO_U_TOKU = 100;

static void IspisiUputstvo() {
    printf("Upotreba:\n");
    printf("  Izvor.exe <konfiguracija>\n");
    printf("      ID trazenog dela se unosi preko tastature\n");
    printf("  Izvor.exe <konfiguracija> <id>\n");
    printf("      salje jedan zahtev i ispisuje rezultat\n");
    printf("  Izvor.exe <konfiguracija> <id> <broj zahteva> [najvise u toku]\n");
    printf("      salje vise zahteva i ispisuje statistiku; ako je ID 0, zahtevi redom traze\n");
    printf("      sve delove iz konfiguracije\n");
    printf("  Uz broj zahteva na kraju moze da stoji: -neodgovoreni <prvi id> <poslednji id>\n");
    printf("      proverava da u svakom odgovoru nedostaju tacno potrosaci iz tog opsega\n");
}

/* Salje jedan zahtev i ceka odgovor, koji ispisuje klijent. Vraca false posle greske. */
static bool PosaljiJedan(Klijent* klijent, uint32_t id) {
    Status status = klijent->Posalji(id);
    if (status == Status::Ok) {
        status = klijent->SacekajSve();
    }
    if (status != Status::Ok) {
        printf("%s\n", status == Status::Prazno ? "Koren ne odgovara"
                                                : "Prekinuta je veza sa korenom");
        return false;
    }
    return true;
}

/* Cita ID-jeve preko tastature dok korisnik ne unese q. */
static int RadiInteraktivno(const Konfiguracija& konfiguracija, Klijent* klijent) {
    IspisiTopologiju(konfiguracija.stablo);
    char linija[64];
    while (true) {
        printf("\nID dela (ENTER za celu drzavu, q za kraj): ");
        fflush(stdout);
        if (fgets(linija, sizeof(linija), stdin) == NULL) {
            return 0;
        }
        linija[strcspn(linija, "\r\n")] = '\0';
        if (strcmp(linija, "q") == 0) {
            return 0;
        }
        uint32_t id = konfiguracija.stablo.Koren()->podaci.id;
        if (linija[0] != '\0' && !ProcitajBroj(linija, UINT32_MAX, &id)) {
            printf("Unesi ceo broj\n");
        } else if (!PosaljiJedan(klijent, id)) {
            return 1;
        }
    }
}

/* Vraca sledeci unutrasnji cvor posle zadatog rednog broja, kruzno. */
static uint32_t SledeciDeo(const Stablo& stablo, unsigned int* redniBroj) {
    const CvorStabla* cvor = NULL;
    do {
        cvor = stablo.PoRedu(*redniBroj);
        *redniBroj = (*redniBroj + 1) % stablo.BrojCvorova();
    } while (cvor->brojDece == 0);
    return cvor->podaci.id;
}

/* Salje zadati broj zahteva i ispisuje statistiku. Vraca 0 ako su svi odgovori ispravni. */
static int PosaljiSeriju(const Konfiguracija& konfiguracija, Klijent* klijent, uint32_t id,
                         uint32_t brojZahteva) {
    ULONGLONG pocetak = GetTickCount64();
    unsigned int redniBroj = 0;
    Status status = Status::Ok;
    for (uint32_t i = 0; i < brojZahteva && status == Status::Ok; i++) {
        status = klijent->Posalji(id != 0 ? id : SledeciDeo(konfiguracija.stablo, &redniBroj));
    }
    if (status == Status::Ok) {
        status = klijent->SacekajSve();
    }
    double sekundi = static_cast<double>(GetTickCount64() - pocetak) / 1000.0;
    klijent->Zatvori(); // posle ovoga nit vise ne menja statistiku

    const StatistikaKlijenta& s = klijent->Statistika();
    unsigned int primljeno = s.potpunih + s.delimicnih + s.nepoznatCilj;
    printf("Poslato zahteva: %u, primljeno odgovora: %u\n", s.poslato, primljeno);
    printf("Potpunih: %u, delimicnih: %u, nepoznat cilj: %u\n", s.potpunih, s.delimicnih,
           s.nepoznatCilj);
    printf("Pogresan zbir: %u, pogresan spisak neodgovorenih: %u, neocekivanih odgovora: %u\n",
           s.pogresanZbir, s.pogresanSpisak, s.neocekivanih);
    if (primljeno > 0) {
        printf("Trajanje zahteva: najkrace %.2f ms, prosecno %.2f ms, p95 %.2f ms, "
               "najduze %.2f ms\n",
               s.najkraceMs, s.ukupnoMs / primljeno, klijent->Percentil(95), s.najduzeMs);
    }
    printf("Ukupno vreme: %.2f s", sekundi);
    if (sekundi > 0) {
        printf(", odgovora u sekundi: %.0f", primljeno / sekundi);
    }
    printf("\n");
    Saobracaj saobracaj = UkupanSaobracaj();
    printf("Poslato bajtova: %" PRIu64 ", primljeno bajtova: %" PRIu64 "\n", saobracaj.poslato,
           saobracaj.primljeno);
    if (status != Status::Ok) {
        printf("Serija nije zavrsena: %s\n", StatusTekst(status));
    }
    return status == Status::Ok && primljeno == brojZahteva && s.pogresanZbir == 0
                   && s.pogresanSpisak == 0 && s.neocekivanih == 0
               ? 0
               : 1;
}

/* Potrosaci za koje se ocekuje da ne odgovore. */
struct OpsegNeodgovorenih {
    bool zadat;
    uint32_t prviId;
    uint32_t poslednjiId;
};

/*
 * Cita opciju -neodgovoreni sa kraja argumenata i smanjuje njihov broj, da ostali ostanu isti kao
 * bez nje. Vraca false ako opcija nije ispravna.
 */
static bool ProcitajOpseg(int* brojArgumenata, char* argumenti[], OpsegNeodgovorenih* opseg) {
    int polozaj = *brojArgumenata - 3;
    if (polozaj < 4 || strcmp(argumenti[polozaj], "-neodgovoreni") != 0) {
        return true;
    }
    *brojArgumenata = polozaj;
    opseg->zadat = true;
    return ProcitajBroj(argumenti[polozaj + 1], UINT32_MAX, &opseg->prviId)
           && ProcitajBroj(argumenti[polozaj + 2], UINT32_MAX, &opseg->poslednjiId)
           && opseg->prviId <= opseg->poslednjiId;
}

/* Povezuje se i radi u izabranom rezimu. Vraca izlazni kod programa. */
static int PokreniIzvor(const Konfiguracija& konfiguracija, int brojArgumenata, uint32_t id,
                        uint32_t brojZahteva, uint32_t najviseUToku,
                        const OpsegNeodgovorenih& opseg) {
    bool serija = brojArgumenata >= 4;
    Klijent klijent;
    if (serija && klijent.PripremiMerenje(brojZahteva) != Status::Ok) {
        printf("Nema memorije za merenje %u zahteva\n", brojZahteva);
        return 1;
    }
    if (opseg.zadat) {
        klijent.OcekujNeodgovorene(opseg.prviId, opseg.poslednjiId);
    }
    Status status = klijent.Povezi(konfiguracija, serija ? najviseUToku : 1, !serija);
    if (status != Status::Ok) {
        printf("Povezivanje sa korenom nije uspelo: %s\n", StatusTekst(status));
        return 1;
    }
    if (serija) {
        return PosaljiSeriju(konfiguracija, &klijent, id, brojZahteva);
    }
    if (brojArgumenata == 3) {
        return PosaljiJedan(&klijent, id) ? 0 : 1;
    }
    return RadiInteraktivno(konfiguracija, &klijent);
}

/* Klijent koji korenu salje zahteve za proracun potrosnje. */
int main(int brojArgumenata, char* argumenti[]) {
#ifdef _DEBUG
    // Pri izlasku iz programa ispisuje curenje memorije u Output prozor.
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

    uint32_t id = 0;
    uint32_t brojZahteva = 1;
    uint32_t najviseUToku = PODRAZUMEVANO_U_TOKU;
    OpsegNeodgovorenih opseg = {};
    if (!ProcitajOpseg(&brojArgumenata, argumenti, &opseg)
        || brojArgumenata < 2 || brojArgumenata > 5
        || (brojArgumenata > 2 && !ProcitajBroj(argumenti[2], UINT32_MAX, &id))
        || (brojArgumenata > 3 && !ProcitajBroj(argumenti[3], NAJVISE_ZAHTEVA, &brojZahteva))
        || (brojArgumenata > 4 && !ProcitajBroj(argumenti[4], NAJVISE_U_TOKU, &najviseUToku))
        || brojZahteva == 0 || najviseUToku == 0) {
        IspisiUputstvo();
        return 1;
    }

    Konfiguracija konfiguracija;
    GreskaKonfiguracije greska = {};
    if (UcitajKonfiguraciju(argumenti[1], &konfiguracija, &greska) != Status::Ok) {
        printf("Konfiguracija nije ucitana (linija %u, cvor %u): %s\n", greska.linija,
               greska.cvorId, greska.opis);
        return 1;
    }
    if (id == 0 && brojArgumenata > 3 && konfiguracija.stablo.Koren()->brojDece == 0) {
        printf("U konfiguraciji nema nijednog dela\n");
        return 1;
    }

    if (MrezaPokreni() != Status::Ok) {
        return 1;
    }
    int rezultat =
        PokreniIzvor(konfiguracija, brojArgumenata, id, brojZahteva, najviseUToku, opseg);
    MrezaUgasi();
    return rezultat;
}
