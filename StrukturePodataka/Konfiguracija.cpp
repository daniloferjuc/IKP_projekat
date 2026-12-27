#include "Konfiguracija.h"

#include <stdio.h>
#include <string.h>

static const unsigned int DUZINA_LINIJE = 512;
static const unsigned int NAJVISE_RECI = 8;
static const unsigned int RECI_U_CVORU = 7;

/* Upisuje opis greske i vraca isti status, da bi poziv stao u jedan return. */
static Status Greska(GreskaKonfiguracije* greska, Status status, unsigned int linija,
                     uint32_t cvorId, const char* opis) {
    greska->linija = linija;
    greska->cvorId = cvorId;
    snprintf(greska->opis, sizeof(greska->opis), "%s", opis);
    return status;
}

static bool JeRazmak(char znak) {
    return znak == ' ' || znak == '\t' || znak == '\r' || znak == '\n';
}

/*
 * Deli liniju na reci, tako sto upisuje '\0' posle svake.
 * Vraca broj reci, a ako ih ima vise od NAJVISE_RECI, vraca NAJVISE_RECI + 1.
 */
static unsigned int PodeliNaReci(char* linija, char* reci[NAJVISE_RECI]) {
    unsigned int broj = 0;
    char* znak = linija;
    while (true) {
        while (JeRazmak(*znak)) {
            znak++;
        }
        if (*znak == '\0') {
            return broj;
        }
        if (broj == NAJVISE_RECI) {
            return NAJVISE_RECI + 1;
        }
        reci[broj] = znak;
        broj++;
        while (*znak != '\0' && !JeRazmak(*znak)) {
            znak++;
        }
        if (*znak != '\0') {
            *znak = '\0';
            znak++;
        }
    }
}

/* Cita ceo broj bez znaka. Vraca false ako tekst nije broj ili je broj veci od najveci. */
static bool ProcitajBroj(const char* tekst, uint32_t najveci, uint32_t* broj) {
    uint64_t vrednost = 0;
    if (*tekst == '\0') {
        return false;
    }
    for (; *tekst != '\0'; tekst++) {
        if (*tekst < '0' || *tekst > '9') {
            return false;
        }
        vrednost = vrednost * 10 + static_cast<uint64_t>(*tekst - '0');
        if (vrednost > najveci) {
            return false;
        }
    }
    *broj = static_cast<uint32_t>(vrednost);
    return true;
}

/* Kopira tekst u polje. Vraca false ako ne moze ceo da stane. */
static bool KopirajTekst(char* odrediste, size_t velicina, const char* tekst) {
    size_t duzina = strlen(tekst);
    if (duzina >= velicina) {
        return false;
    }
    memcpy(odrediste, tekst, duzina + 1);
    return true;
}

/* Cita T ili R. Vrednost 0 znaci da vreme jos nije zadato. */
static Status ObradiVreme(char* reci[], unsigned int brojReci, uint32_t* vreme,
                          unsigned int linija, GreskaKonfiguracije* greska) {
    if (*vreme != 0) {
        return Greska(greska, Status::NeispravanFormat, linija, 0, "T ili R je zadato dva puta");
    }
    if (brojReci != 2 || !ProcitajBroj(reci[1], NAJVECE_VREME_MS, vreme) || *vreme == 0) {
        *vreme = 0;
        return Greska(greska, Status::NeispravanFormat, linija, 0,
                      "vreme mora biti ceo broj ms od 1 do 3600000");
    }
    return Status::Ok;
}

/* Cita jedan cvor i dodaje ga u stablo. */
static Status ObradiCvor(char* reci[], unsigned int brojReci, Stablo* stablo,
                         unsigned int linija, GreskaKonfiguracije* greska) {
    if (brojReci != RECI_U_CVORU) {
        return Greska(greska, Status::NeispravanFormat, linija, 0,
                      "ocekuje se: cvor id roditeljId naziv adresa port potrosnja");
    }

    PodaciCvora podaci = {};
    uint32_t port = 0;
    if (!ProcitajBroj(reci[1], UINT32_MAX, &podaci.id) || podaci.id == 0) {
        return Greska(greska, Status::NeispravanFormat, linija, 0, "neispravan ID cvora");
    }
    if (!ProcitajBroj(reci[2], UINT32_MAX, &podaci.roditeljId)) {
        return Greska(greska, Status::NeispravanFormat, linija, podaci.id,
                      "neispravan ID roditelja");
    }
    if (!KopirajTekst(podaci.naziv, sizeof(podaci.naziv), reci[3])) {
        return Greska(greska, Status::NeispravanFormat, linija, podaci.id, "naziv je predugacak");
    }
    if (!KopirajTekst(podaci.adresa, sizeof(podaci.adresa), reci[4])) {
        return Greska(greska, Status::NeispravanFormat, linija, podaci.id, "adresa je predugacka");
    }
    if (!ProcitajBroj(reci[5], UINT16_MAX, &port) || port == 0) {
        return Greska(greska, Status::NeispravanFormat, linija, podaci.id, "neispravan port");
    }
    if (!ProcitajBroj(reci[6], UINT32_MAX, &podaci.potrosnja)) {
        return Greska(greska, Status::NeispravanFormat, linija, podaci.id,
                      "neispravna potrosnja");
    }
    podaci.port = static_cast<uint16_t>(port);

    Status status = stablo->Dodaj(podaci);
    if (status != Status::Ok) {
        return Greska(greska, status, linija, podaci.id, "cvor ne moze da se doda");
    }
    return Status::Ok;
}

/* Cita sve linije otvorenog fajla. */
static Status ObradiFajl(FILE* fajl, Konfiguracija* konfiguracija, GreskaKonfiguracije* greska) {
    char bafer[DUZINA_LINIJE];
    unsigned int linija = 0;

    while (fgets(bafer, sizeof(bafer), fajl) != NULL) {
        linija++;
        size_t duzina = strlen(bafer);
        if (duzina == sizeof(bafer) - 1 && bafer[duzina - 1] != '\n') {
            return Greska(greska, Status::NeispravanFormat, linija, 0, "linija je predugacka");
        }

        // Notepad na pocetak UTF-8 fajla moze da upise oznaku (BOM) od tri bajta.
        char* pocetak = bafer;
        if (linija == 1 && strncmp(bafer, "\xEF\xBB\xBF", 3) == 0) {
            pocetak += 3;
        }

        char* reci[NAJVISE_RECI] = {};
        unsigned int brojReci = PodeliNaReci(pocetak, reci);
        if (brojReci == 0 || reci[0][0] == '#') {
            continue;
        }

        Status status;
        if (strcmp(reci[0], "T") == 0) {
            status = ObradiVreme(reci, brojReci, &konfiguracija->cekanjeListaMs, linija, greska);
        } else if (strcmp(reci[0], "R") == 0) {
            status = ObradiVreme(reci, brojReci, &konfiguracija->rezervaMs, linija, greska);
        } else if (strcmp(reci[0], "cvor") == 0) {
            status = ObradiCvor(reci, brojReci, &konfiguracija->stablo, linija, greska);
        } else {
            status = Greska(greska, Status::NeispravanFormat, linija, 0,
                            "linija mora da pocne sa T, R, cvor ili #");
        }
        if (status != Status::Ok) {
            return status;
        }
    }
    if (ferror(fajl)) {
        return Greska(greska, Status::GreskaSistema, linija, 0, "greska pri citanju fajla");
    }
    return Status::Ok;
}

/* Vraca opis greske koju je prijavila metoda Stablo::Povezi. */
static const char* OpisGreskeStabla(Status status) {
    switch (status) {
    case Status::Prazno:              return "nije zadat nijedan cvor";
    case Status::VecPostoji:          return "dva cvora imaju isti ID";
    case Status::NijePronadjeno:      return "roditelj cvora ne postoji";
    case Status::NeispravnaStruktura: return "nema tacno jednog korena, postoji ciklus, "
                                             "ili potrosnju ima cvor sa decom";
    default:                          return "stablo ne moze da se poveze";
    }
}

/*
 * Cvor koji ima decu mora sam da koristi svoju adresu i port. Isti par mogu da dele samo
 * potrosaci, jer oni rade u istom procesu.
 */
static Status ProveriAdrese(const Stablo& stablo, GreskaKonfiguracije* greska) {
    for (unsigned int i = 0; i < stablo.BrojCvorova(); i++) {
        const CvorStabla* cvor = stablo.PoRedu(i);
        if (cvor->brojDece == 0) {
            continue;
        }
        for (unsigned int j = 0; j < stablo.BrojCvorova(); j++) {
            const CvorStabla* drugi = stablo.PoRedu(j);
            if (drugi != cvor && drugi->podaci.port == cvor->podaci.port
                && strcmp(drugi->podaci.adresa, cvor->podaci.adresa) == 0) {
                return Greska(greska, Status::NeispravnaStruktura, 0, drugi->podaci.id,
                              "adresu i port vec koristi cvor koji ima decu");
            }
        }
    }
    return Status::Ok;
}

/* Povezuje stablo i proverava konfiguraciju kao celinu. */
static Status ZavrsiKonfiguraciju(Konfiguracija* konfiguracija, GreskaKonfiguracije* greska) {
    if (konfiguracija->cekanjeListaMs == 0 || konfiguracija->rezervaMs == 0) {
        return Greska(greska, Status::NeispravanFormat, 0, 0, "nedostaje T ili R");
    }

    uint32_t sporniId = 0;
    Status status = konfiguracija->stablo.Povezi(&sporniId);
    if (status != Status::Ok) {
        const char* opis = OpisGreskeStabla(status);
        // Pozivalac ne treba da pomesa ova dva ishoda sa fajlom koji ne postoji.
        if (status == Status::Prazno) {
            status = Status::NeispravanFormat;
        } else if (status == Status::NijePronadjeno) {
            status = Status::NeispravnaStruktura;
        }
        return Greska(greska, status, 0, sporniId, opis);
    }

    // Ukupan budzet korena, T + h * R, salje se u polju od 32 bita.
    uint64_t budzet = konfiguracija->cekanjeListaMs
                      + static_cast<uint64_t>(konfiguracija->stablo.Koren()->visina)
                            * konfiguracija->rezervaMs;
    if (budzet > UINT32_MAX) {
        return Greska(greska, Status::NeispravnaStruktura, 0, 0,
                      "R je preveliko za ovako duboko stablo");
    }
    return ProveriAdrese(konfiguracija->stablo, greska);
}

Status UcitajKonfiguraciju(const char* putanja, Konfiguracija* konfiguracija,
                           GreskaKonfiguracije* greska) {
    GreskaKonfiguracije nevazno;
    if (greska == NULL) {
        greska = &nevazno;
    }
    Greska(greska, Status::Ok, 0, 0, "");

    if (putanja == NULL || konfiguracija == NULL || konfiguracija->stablo.BrojCvorova() != 0) {
        return Greska(greska, Status::NeispravanParametar, 0, 0, "neispravan poziv");
    }

    FILE* fajl = NULL;
    if (fopen_s(&fajl, putanja, "r") != 0 || fajl == NULL) {
        return Greska(greska, Status::NijePronadjeno, 0, 0, "fajl ne moze da se otvori");
    }

    konfiguracija->cekanjeListaMs = 0;
    konfiguracija->rezervaMs = 0;
    Status status = ObradiFajl(fajl, konfiguracija, greska);
    fclose(fajl);
    if (status == Status::Ok) {
        status = ZavrsiKonfiguraciju(konfiguracija, greska);
    }

    if (status != Status::Ok) {
        konfiguracija->stablo.Unisti();
        konfiguracija->cekanjeListaMs = 0;
        konfiguracija->rezervaMs = 0;
    }
    return status;
}
