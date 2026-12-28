#include "Stablo.h"

#include <stdlib.h>
#include <string.h>

static const unsigned int POCETNI_KAPACITET = 16;
static const unsigned int NAJVISE_CVOROVA = 1u << 24;

/* Poredi cvorove po ID-ju, za qsort. */
static int UporediPoId(const void* prvi, const void* drugi) {
    uint32_t a = static_cast<const CvorStabla*>(prvi)->podaci.id;
    uint32_t b = static_cast<const CvorStabla*>(drugi)->podaci.id;
    return (a > b) - (a < b);
}

Stablo::Stablo()
    : cvorovi(NULL), brojCvorova(0), kapacitet(0), svaDeca(NULL), sviPotrosaci(NULL),
      koren(NULL), povezano(false) {
}

Stablo::~Stablo() {
    Unisti();
}

Status Stablo::Dodaj(const PodaciCvora& podaci) {
    if (povezano || podaci.id == 0) {
        return Status::NeispravanParametar;
    }
    if (brojCvorova == kapacitet) {
        if (kapacitet >= NAJVISE_CVOROVA) {
            return Status::NemaMemorije;
        }
        unsigned int noviKapacitet = kapacitet == 0 ? POCETNI_KAPACITET : kapacitet * 2;
        CvorStabla* novi = static_cast<CvorStabla*>(
            realloc(cvorovi, static_cast<size_t>(noviKapacitet) * sizeof(CvorStabla)));
        if (novi == NULL) {
            return Status::NemaMemorije;
        }
        cvorovi = novi;
        kapacitet = noviKapacitet;
    }

    CvorStabla* cvor = &cvorovi[brojCvorova];
    memset(cvor, 0, sizeof(CvorStabla));
    cvor->podaci = podaci;
    cvor->podaci.naziv[DUZINA_NAZIVA - 1] = '\0';
    cvor->podaci.adresa[DUZINA_ADRESE - 1] = '\0';
    brojCvorova++;
    return Status::Ok;
}

Status Stablo::Povezi(uint32_t* sporniId) {
    uint32_t nevazno = 0;
    if (sporniId == NULL) {
        sporniId = &nevazno;
    }
    *sporniId = 0;

    if (povezano) {
        return Status::NeispravanParametar;
    }
    if (brojCvorova == 0) {
        return Status::Prazno;
    }

    // Nizovi mogu da postoje od prethodnog neuspelog poziva, sa manje cvorova.
    free(svaDeca);
    free(sviPotrosaci);
    svaDeca = static_cast<CvorStabla**>(calloc(brojCvorova, sizeof(CvorStabla*)));
    sviPotrosaci = static_cast<CvorStabla**>(calloc(brojCvorova, sizeof(CvorStabla*)));
    if (svaDeca == NULL || sviPotrosaci == NULL) {
        return Status::NemaMemorije;
    }

    // Posle sortiranja se cvorovi vise ne pomeraju, pa pokazivaci na njih ostaju ispravni.
    qsort(cvorovi, brojCvorova, sizeof(CvorStabla), UporediPoId);

    Status rezultat = PoveziRoditelje(sporniId);
    if (rezultat != Status::Ok) {
        return rezultat;
    }
    PoveziDecu();

    for (unsigned int i = 0; i < brojCvorova; i++) {
        if (cvorovi[i].brojDece > 0 && cvorovi[i].podaci.potrosnja != 0) {
            *sporniId = cvorovi[i].podaci.id;
            return Status::NeispravnaStruktura;
        }
    }

    // Cvorovi u ciklusu imaju roditelje, ali se do njih ne moze doci od korena.
    if (Obidji() != brojCvorova) {
        for (unsigned int i = 0; i < brojCvorova; i++) {
            if (cvorovi[i].brojPotrosaca == 0) {
                *sporniId = cvorovi[i].podaci.id;
                break;
            }
        }
        return Status::NeispravnaStruktura;
    }

    povezano = true;
    return Status::Ok;
}

Status Stablo::PoveziRoditelje(uint32_t* sporniId) {
    koren = NULL;
    for (unsigned int i = 0; i < brojCvorova; i++) {
        cvorovi[i].roditelj = NULL;
        cvorovi[i].brojDece = 0;
        cvorovi[i].brojPotrosaca = 0;
        if (i > 0 && cvorovi[i].podaci.id == cvorovi[i - 1].podaci.id) {
            *sporniId = cvorovi[i].podaci.id;
            return Status::VecPostoji;
        }
    }

    for (unsigned int i = 0; i < brojCvorova; i++) {
        CvorStabla* cvor = &cvorovi[i];
        if (cvor->podaci.roditeljId == 0) {
            if (koren != NULL) {
                *sporniId = cvor->podaci.id;
                return Status::NeispravnaStruktura;
            }
            koren = cvor;
            continue;
        }
        cvor->roditelj = NadjiSortiran(cvor->podaci.roditeljId);
        if (cvor->roditelj == NULL) {
            *sporniId = cvor->podaci.id;
            return Status::NijePronadjeno;
        }
        cvor->roditelj->brojDece++;
    }
    return koren != NULL ? Status::Ok : Status::NeispravnaStruktura;
}

void Stablo::PoveziDecu() {
    // Svaki cvor dobija svoj deo zajednickog niza, a brojDece se zatim broji ponovo
    // dok se deca upisuju.
    unsigned int pocetak = 0;
    for (unsigned int i = 0; i < brojCvorova; i++) {
        cvorovi[i].deca = &svaDeca[pocetak];
        pocetak += cvorovi[i].brojDece;
        cvorovi[i].brojDece = 0;
    }
    for (unsigned int i = 0; i < brojCvorova; i++) {
        CvorStabla* roditelj = cvorovi[i].roditelj;
        if (roditelj != NULL) {
            cvorovi[i].redniBrojDeteta = roditelj->brojDece;
            roditelj->deca[roditelj->brojDece] = &cvorovi[i];
            roditelj->brojDece++;
        }
    }
}

unsigned int Stablo::Obidji() {
    // Bez rekurzije, da duboko stablo ne bi prepunilo stek. Potrosaci se upisuju
    // redom, pa su potrosaci svakog podstabla uzastopni u nizu.
    unsigned int obidjeno = 0;
    unsigned int brojPotrosaca = 0;
    CvorStabla* cvor = koren;

    while (cvor != NULL) {
        // Silazak: cvor se obilazi prvi put.
        obidjeno++;
        cvor->dubina = cvor->roditelj != NULL ? cvor->roditelj->dubina + 1 : 0;
        cvor->visina = 0;
        cvor->brojUnutrasnjih = cvor->brojDece > 0 ? 1 : 0;
        cvor->potrosaci = &sviPotrosaci[brojPotrosaca];
        if (cvor->brojDece > 0) {
            cvor = cvor->deca[0];
            continue;
        }
        sviPotrosaci[brojPotrosaca] = cvor;
        brojPotrosaca++;
        cvor->brojPotrosaca = 1;

        // Povratak: zavrsen cvor se dodaje roditelju, pa se prelazi na sledece dete.
        while (cvor != NULL) {
            CvorStabla* roditelj = cvor->roditelj;
            if (roditelj == NULL) {
                cvor = NULL;
                break;
            }
            roditelj->brojPotrosaca += cvor->brojPotrosaca;
            roditelj->brojUnutrasnjih += cvor->brojUnutrasnjih;
            if (roditelj->visina < cvor->visina + 1) {
                roditelj->visina = cvor->visina + 1;
            }
            unsigned int sledece = cvor->redniBrojDeteta + 1;
            if (sledece < roditelj->brojDece) {
                cvor = roditelj->deca[sledece];
                break;
            }
            cvor = roditelj;
        }
    }
    return obidjeno;
}

CvorStabla* Stablo::NadjiSortiran(uint32_t id) const {
    // Binarna pretraga.
    unsigned int levo = 0;
    unsigned int desno = brojCvorova;
    while (levo < desno) {
        unsigned int sredina = levo + (desno - levo) / 2;
        if (cvorovi[sredina].podaci.id < id) {
            levo = sredina + 1;
        } else {
            desno = sredina;
        }
    }
    if (levo < brojCvorova && cvorovi[levo].podaci.id == id) {
        return &cvorovi[levo];
    }
    return NULL;
}

const CvorStabla* Stablo::Koren() const {
    return povezano ? koren : NULL;
}

const CvorStabla* Stablo::Nadji(uint32_t id) const {
    return povezano ? NadjiSortiran(id) : NULL;
}

const CvorStabla* Stablo::NadjiGranu(const CvorStabla* od, uint32_t ciljniId) const {
    if (od == NULL) {
        return NULL;
    }
    const CvorStabla* cvor = Nadji(ciljniId);
    while (cvor != NULL && cvor->roditelj != od) {
        cvor = cvor->roditelj;
    }
    return cvor;
}

const CvorStabla* Stablo::PoRedu(unsigned int redniBroj) const {
    return povezano && redniBroj < brojCvorova ? &cvorovi[redniBroj] : NULL;
}

unsigned int Stablo::BrojCvorova() const {
    return brojCvorova;
}

void Stablo::Unisti() {
    free(cvorovi);
    free(svaDeca);
    free(sviPotrosaci);
    cvorovi = NULL;
    svaDeca = NULL;
    sviPotrosaci = NULL;
    koren = NULL;
    brojCvorova = 0;
    kapacitet = 0;
    povezano = false;
}
