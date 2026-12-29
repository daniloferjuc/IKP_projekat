#ifdef _DEBUG
#define _CRTDBG_MAP_ALLOC
#include <stdlib.h>
#include <crtdbg.h>
#endif

#include <winsock2.h>
#include <conio.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "Konfiguracija.h"
#include "Mreza.h"
#include "ServerCvora.h"
#include "Veza.h"

static const int TASTER_ENTER = 13;

static HANDLE zaustavljanje = NULL;     // dogadjaj: korisnik je zatrazio gasenje
static HANDLE ugasen = NULL;            // dogadjaj: gasenje je zavrseno

static void IspisiUputstvo() {
    printf("Upotreba: Cvor.exe <konfiguracija> <id> [opcije]\n");
    printf("  -kasni <id> <ms>     potrosac odgovara tek posle zadatog vremena\n");
    printf("  -iskljucen <id>      potrosac ne odgovara\n");
    printf("  -radnika <broj>      broj radnih niti, od 1 do %u\n", NAJVISE_RADNIKA);
    printf("  -cekaj <ms>          najduze cekanje na povezivanje sa decom\n");
    printf("  -dogadjaj <naziv>    imenovani dogadjaj koji gasi cvor umesto tastera ENTER\n");
    printf("Opcije za potrosace vaze samo za one koji rade u ovom procesu.\n");
}

/* Poziva je sistem iz posebne niti na Ctrl+C, Ctrl+Break i zatvaranje prozora. */
static BOOL WINAPI ObradiPrekid(DWORD vrsta) {
    SetEvent(zaustavljanje);
    if (vrsta == CTRL_CLOSE_EVENT) {
        // Posle povratka iz ove funkcije sistem odmah prekida program.
        WaitForSingleObject(ugasen, INFINITE);
    }
    return TRUE;
}

/* Cita opcije koje ne zavise od potrosaca. Vraca false ako neka opcija nije ispravna. */
static bool ProcitajOpcije(int brojArgumenata, char* argumenti[], PodesavanjaCvora* podesavanja) {
    for (int i = 3; i < brojArgumenata; i++) {
        int preostalo = brojArgumenata - i - 1;
        uint32_t broj = 0;
        if (strcmp(argumenti[i], "-kasni") == 0 && preostalo >= 2) {
            i += 2;
        } else if (strcmp(argumenti[i], "-iskljucen") == 0 && preostalo >= 1) {
            i++;
        } else if (strcmp(argumenti[i], "-dogadjaj") == 0 && preostalo >= 1) {
            i++;
        } else if (strcmp(argumenti[i], "-radnika") == 0 && preostalo >= 1
                   && ProcitajBroj(argumenti[i + 1], NAJVISE_RADNIKA, &broj) && broj > 0) {
            podesavanja->brojRadnika = broj;
            i++;
        } else if (strcmp(argumenti[i], "-cekaj") == 0 && preostalo >= 1
                   && ProcitajBroj(argumenti[i + 1], NAJVECE_VREME_MS, &broj) && broj > 0) {
            podesavanja->cekanjeDeceMs = broj;
            i++;
        } else {
            printf("Neispravna opcija: %s\n", argumenti[i]);
            return false;
        }
    }
    return true;
}

/*
 * Vraca naziv dogadjaja koji gasi cvor, ili NULL ako nije zadat. Svi procesi pokrenuti sa istim
 * nazivom dele isti dogadjaj, pa skripta moze sve da ih ugasi odjednom.
 */
static const char* NazivDogadjaja(int brojArgumenata, char* argumenti[]) {
    for (int i = 3; i + 1 < brojArgumenata; i++) {
        if (strcmp(argumenti[i], "-dogadjaj") == 0) {
            return argumenti[i + 1];
        }
    }
    return NULL;
}

/* Primenjuje opcije -kasni i -iskljucen. Vraca false ako neka nije ispravna. */
static bool PodesiPotrosace(int brojArgumenata, char* argumenti[], ServerCvora* server) {
    for (int i = 3; i + 1 < brojArgumenata; i++) {
        bool kasni = strcmp(argumenti[i], "-kasni") == 0;
        if (!kasni && strcmp(argumenti[i], "-iskljucen") != 0) {
            i++; // ostale opcije imaju jednu vrednost
            continue;
        }
        uint32_t id = 0;
        uint32_t kasnjenjeMs = 0;
        if (!ProcitajBroj(argumenti[i + 1], UINT32_MAX, &id)
            || (kasni && !ProcitajBroj(argumenti[i + 2], NAJVECE_VREME_MS, &kasnjenjeMs))
            || server->PodesiPotrosaca(id, kasnjenjeMs, !kasni) != Status::Ok) {
            printf("Neispravna vrednost ili potrosac nije u ovom procesu: %s %s\n", argumenti[i],
                   argumenti[i + 1]);
            return false;
        }
        i += kasni ? 2 : 1;
    }
    return true;
}

/*
 * Ceka Ctrl+C, zatvaranje prozora, zadati dogadjaj ili taster ENTER. Kada je dogadjaj zadat,
 * tastatura se ne cita, jer cvorovi pokrenuti iz skripte dele jednu konzolu.
 */
static void SacekajZaustavljanje(bool citajTastaturu) {
    if (!citajTastaturu) {
        WaitForSingleObject(zaustavljanje, INFINITE);
        return;
    }
    while (WaitForSingleObject(zaustavljanje, 100) == WAIT_TIMEOUT) {
        if (_kbhit() && _getch() == TASTER_ENTER) {
            return;
        }
    }
}

static void IspisiStatistiku(const StatistikaCvora& s) {
    printf("Primljeno zahteva: %ld (najvise u redu: %ld)\n", static_cast<long>(s.primljeno),
           static_cast<long>(s.najveciRed));
    printf("Potpunih: %ld, delimicnih: %ld, nepoznat cilj: %ld\n", static_cast<long>(s.potpunih),
           static_cast<long>(s.delimicnih), static_cast<long>(s.nepoznatCilj));
    printf("Ignorisanih zakasnelih odgovora: %ld\n", static_cast<long>(s.zakasnelih));
    Saobracaj saobracaj = UkupanSaobracaj();
    printf("Poslato bajtova: %" PRIu64 ", primljeno bajtova: %" PRIu64 "\n", saobracaj.poslato,
           saobracaj.primljeno);
}

/* Pravi cvor, pokrece ga i ceka gasenje. Vraca izlazni kod programa. */
static int PokreniCvor(const Konfiguracija& konfiguracija, uint32_t id, int brojArgumenata,
                       char* argumenti[]) {
    PodesavanjaCvora podesavanja;
    if (!ProcitajOpcije(brojArgumenata, argumenti, &podesavanja)) {
        IspisiUputstvo();
        return 1;
    }

    ServerCvora server;
    Status status = server.Napravi(konfiguracija, id, podesavanja);
    if (status != Status::Ok) {
        printf("Cvor %u nije napravljen: %s\n", id, StatusTekst(status));
        return 1;
    }
    if (!PodesiPotrosace(brojArgumenata, argumenti, &server)) {
        return 1;
    }

    const PodaciCvora& podaci = konfiguracija.stablo.Nadji(id)->podaci;
    printf("Cvor %s (%u) osluskuje na %s:%u\n", podaci.naziv, id, podaci.adresa, podaci.port);
    status = server.Pokreni(zaustavljanje);
    if (status != Status::Ok) {
        printf("Cvor nije pokrenut: %s\n", StatusTekst(status));
        return 1;
    }

    printf("Cvor je spreman. ENTER ili Ctrl+C za gasenje.\n");
    SacekajZaustavljanje(NazivDogadjaja(brojArgumenata, argumenti) == NULL);
    printf("Gasenje...\n");
    server.Zaustavi();
    IspisiStatistiku(server.Statistika());
    return 0;
}

/* Cvor stabla: koren, medjucvor ili proces sa potrosacima. */
int main(int brojArgumenata, char* argumenti[]) {
#ifdef _DEBUG
    // Pri izlasku iz programa ispisuje curenje memorije u Output prozor.
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

    // Bez bafera, da bi se poruke odmah videle i kada je izlaz preusmeren u fajl.
    setvbuf(stdout, NULL, _IONBF, 0);

    uint32_t id = 0;
    if (brojArgumenata < 3 || !ProcitajBroj(argumenti[2], UINT32_MAX, &id)) {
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

    int rezultat = 1;
    zaustavljanje = CreateEvent(NULL, TRUE, FALSE, NazivDogadjaja(brojArgumenata, argumenti));
    ugasen = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (zaustavljanje == NULL || ugasen == NULL || !SetConsoleCtrlHandler(ObradiPrekid, TRUE)) {
        printf("Program nije mogao da se pripremi za rad\n");
    } else if (MrezaPokreni() == Status::Ok) {
        rezultat = PokreniCvor(konfiguracija, id, brojArgumenata, argumenti);
        MrezaUgasi();
    }

    if (ugasen != NULL) {
        SetEvent(ugasen);
        SetConsoleCtrlHandler(ObradiPrekid, FALSE);
        CloseHandle(ugasen);
    }
    if (zaustavljanje != NULL) {
        CloseHandle(zaustavljanje);
    }
    return rezultat;
}
