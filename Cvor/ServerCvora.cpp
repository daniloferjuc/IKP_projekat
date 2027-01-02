#include "ServerCvora.h"

#include <stdio.h>
#include <stdlib.h>
#include <new>

#include "Rokovi.h"
#include "SkupSoketa.h"

/*
 * Najduze cekanje u select(). Toliko moze da kasni ono sto select() ne vidi: nov ostatak za
 * slanje, prekid veze iz druge niti i gasenje.
 */
static const DWORD CEKANJE_SELECTA_MS = 20;
static const DWORD CEKANJE_PUNOG_REDA_MS = 1;
static const DWORD KORAK_TAJMERA_MS = 10;

/* Posle ovoliko poruka sa jedne veze prelazi se na sledecu, da jedna ne bi zadrzala ostale. */
static const unsigned int PORUKA_PO_VEZI = 64;

static const unsigned int OCEKIVANO_ZAHTEVA = 1024;

static bool JeSignaliziran(HANDLE dogadjaj) {
    return WaitForSingleObject(dogadjaj, 0) == WAIT_OBJECT_0;
}

/* Ceka kraj niti i zatvara njen handle. */
static void SacekajNit(HANDLE* nit) {
    if (*nit != NULL) {
        WaitForSingleObject(*nit, INFINITE);
        CloseHandle(*nit);
        *nit = NULL;
    }
}

static void ZatvoriDogadjaj(HANDLE* dogadjaj) {
    if (*dogadjaj != NULL) {
        CloseHandle(*dogadjaj);
        *dogadjaj = NULL;
    }
}

ServerCvora::ServerCvora()
    : konfiguracija(NULL), cvor(NULL), podesavanja(), red(), mapa(), ulazneVeze(), vezeDece(),
      potrosaci(), statistika(), sacuvani(NULL), poslednjiInterniId(0), gasenje(NULL),
      prijemZavrsen(NULL), krajObrade(NULL), krajSlanja(NULL), nitPrijem(NULL),
      nitKolektor(NULL), nitTajmer(NULL), radnici(), brojRadnika(0) {
}

ServerCvora::~ServerCvora() {
    Zaustavi();
    ZatvoriDogadjaj(&gasenje);
    ZatvoriDogadjaj(&prijemZavrsen);
    ZatvoriDogadjaj(&krajObrade);
    ZatvoriDogadjaj(&krajSlanja);
}

Status ServerCvora::Napravi(const Konfiguracija& novaKonfiguracija, uint32_t id,
                            const PodesavanjaCvora& novaPodesavanja) {
    if (cvor != NULL || novaPodesavanja.brojRadnika == 0
        || novaPodesavanja.brojRadnika > NAJVISE_RADNIKA) {
        return Status::NeispravanParametar;
    }
    konfiguracija = &novaKonfiguracija;
    podesavanja = novaPodesavanja;
    cvor = konfiguracija->stablo.Nadji(id);
    if (cvor == NULL) {
        return Status::NijePronadjeno;
    }

    gasenje = CreateEvent(NULL, TRUE, FALSE, NULL);
    prijemZavrsen = CreateEvent(NULL, TRUE, FALSE, NULL);
    krajObrade = CreateEvent(NULL, TRUE, FALSE, NULL);
    krajSlanja = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (gasenje == NULL || prijemZavrsen == NULL || krajObrade == NULL || krajSlanja == NULL) {
        return Status::GreskaSistema;
    }

    Status status = red.Napravi(podesavanja.kapacitetReda);
    if (status == Status::Ok) {
        status = mapa.Napravi(OCEKIVANO_ZAHTEVA);
    }
    if (status == Status::Ok) {
        status = cvor->brojDece > 0 ? vezeDece.Napravi(cvor)
                                    : potrosaci.Napravi(*konfiguracija, cvor);
    }
    if (status == Status::Ok) {
        status = ulazneVeze.Napravi(cvor->podaci.adresa, cvor->podaci.port);
    }
    return status;
}

Status ServerCvora::PodesiPotrosaca(uint32_t id, DWORD kasnjenjeMs, bool iskljucen) {
    return potrosaci.Podesi(id, kasnjenjeMs, iskljucen);
}

Status ServerCvora::Pokreni(HANDLE prekid) {
    if (cvor->brojDece > 0) {
        unsigned int nepovezanih = vezeDece.PoveziSve(podesavanja.cekanjeDeceMs, prekid);
        if (nepovezanih > 0) {
            printf("Broj veza sa decom koje nisu uspostavljene: %u\n", nepovezanih);
        }
        nitKolektor = CreateThread(NULL, 0, NitKolektor, this, 0, NULL);
        if (nitKolektor == NULL) {
            return Status::GreskaSistema;
        }
    }
    nitTajmer = CreateThread(NULL, 0, NitTajmer, this, 0, NULL);
    if (nitTajmer == NULL) {
        return Status::GreskaSistema;
    }
    while (brojRadnika < podesavanja.brojRadnika) {
        radnici[brojRadnika] = CreateThread(NULL, 0, NitRadnik, this, 0, NULL);
        if (radnici[brojRadnika] == NULL) {
            return Status::GreskaSistema;
        }
        brojRadnika++;
    }
    // Poslednja, da zahtevi ne bi poceli da stizu pre nego sto ima ko da ih obradi.
    nitPrijem = CreateThread(NULL, 0, NitPrijem, this, 0, NULL);
    return nitPrijem != NULL ? Status::Ok : Status::GreskaSistema;
}

void ServerCvora::Zaustavi() {
    if (gasenje == NULL || prijemZavrsen == NULL || krajObrade == NULL || krajSlanja == NULL) {
        return; // Napravi nije uspeo, pa nijedna nit nije pokrenuta
    }

    SetEvent(gasenje);
    if (nitPrijem != NULL) {
        WaitForSingleObject(prijemZavrsen, INFINITE);
    }

    // Radne niti prvo obrade sve sto je ostalo u redu.
    red.Zatvori();
    for (unsigned int i = 0; i < brojRadnika; i++) {
        SacekajNit(&radnici[i]);
    }
    brojRadnika = 0;

    // Svaki zahtev u mapi se zavrsava odgovorima dece ili istekom roka, a odlozen odgovor se
    // salje samo ako stize pre svog roka. Zato ovo ne traje duze od budzeta jednog zahteva.
    potrosaci.OdbaciZakasnele();
    while (nitTajmer != NULL && (mapa.BrojElemenata() > 0 || potrosaci.ImaOdlozenih())) {
        Sleep(KORAK_TAJMERA_MS);
    }

    // Prazna mapa ne znaci da je i poslednji odgovor predat vezi, jer se stanje prvo uklanja iz
    // mape, pa se salje. Zato se prvo ceka kraj svih niti koje prave odgovore.
    SetEvent(krajObrade);
    SacekajNit(&nitTajmer);
    SacekajNit(&nitKolektor);

    // Tek sada novih odgovora sigurno nema, pa Nit-Prijem salje ostatke i zavrsava.
    SetEvent(krajSlanja);
    SacekajNit(&nitPrijem);
}

/* Cita brojac koji druge niti mozda upravo menjaju. */
static LONG ProcitajBrojac(LONG* brojac) {
    return InterlockedCompareExchange(brojac, 0, 0);
}

StatistikaCvora ServerCvora::Statistika() {
    StatistikaCvora trenutna;
    trenutna.primljeno = ProcitajBrojac(&statistika.primljeno);
    trenutna.potpunih = ProcitajBrojac(&statistika.potpunih);
    trenutna.delimicnih = ProcitajBrojac(&statistika.delimicnih);
    trenutna.nepoznatCilj = ProcitajBrojac(&statistika.nepoznatCilj);
    trenutna.zakasnelih = ProcitajBrojac(&statistika.zakasnelih);
    trenutna.najveciRed = ProcitajBrojac(&statistika.najveciRed);
    return trenutna;
}

DWORD WINAPI ServerCvora::NitPrijem(LPVOID parametar) {
    static_cast<ServerCvora*>(parametar)->Prijem();
    return 0;
}

DWORD WINAPI ServerCvora::NitRadnik(LPVOID parametar) {
    ServerCvora* server = static_cast<ServerCvora*>(parametar);
    void* element = NULL;
    while (server->red.Uzmi(&element, INFINITE) == Status::Ok) {
        PrimljenZahtev* primljen = static_cast<PrimljenZahtev*>(element);
        server->ObradiZahtev(*primljen);
        free(primljen);
    }
    return 0;
}

DWORD WINAPI ServerCvora::NitKolektor(LPVOID parametar) {
    static_cast<ServerCvora*>(parametar)->Kolektor();
    return 0;
}

DWORD WINAPI ServerCvora::NitTajmer(LPVOID parametar) {
    static_cast<ServerCvora*>(parametar)->Tajmer();
    return 0;
}

void ServerCvora::Prijem() {
    SkupSoketa skup;
    unsigned int prvoMesto = 0;     // svaki prolaz pocinje od druge veze
    while (true) {
        bool gasiSe = JeSignaliziran(gasenje);
        if (gasiSe && sacuvani == NULL) {
            SetEvent(prijemZavrsen);
            if (JeSignaliziran(krajSlanja) && !ulazneVeze.ImaNeposlatog()) {
                return;
            }
        }

        // Dok je red pun, novi zahtevi se ne citaju, ali se odgovori i dalje salju.
        bool prima = !gasiSe && sacuvani == NULL;
        DWORD cekanje = CEKANJE_SELECTA_MS;
        if (sacuvani != NULL) {
            cekanje = CEKANJE_PUNOG_REDA_MS;
        } else if (prima && ulazneVeze.ImaCeluPoruku()) {
            cekanje = 0;
        }
        skup.Isprazni();
        ulazneVeze.DodajUSkup(&skup, prima, !gasiSe);
        skup.Cekaj(cekanje);

        if (sacuvani != NULL) {
            DodajSacuvani();
        }
        if (!gasiSe) {
            ulazneVeze.PrihvatiNove(skup);
        }
        for (unsigned int i = 0; i < NAJVISE_ULAZNIH_VEZA; i++) {
            unsigned int mesto = (prvoMesto + i) % NAJVISE_ULAZNIH_VEZA;
            Veza* veza = ulazneVeze.NaMestu(mesto);
            if (veza == NULL) {
                continue;
            }
            if (!OdrzavajVezu(veza, skup)) {
                printf("Zatvara se ulazna veza: prekinuta je ili slanje ne napreduje\n");
                ulazneVeze.Zatvori(mesto);
            } else if (prima && (skup.MozeCitanje(veza->Soket()) || veza->ImaCeluPoruku())) {
                CitajZahteve(mesto);
            }
        }
        prvoMesto = (prvoMesto + 1) % NAJVISE_ULAZNIH_VEZA;
    }
}

void ServerCvora::CitajZahteve(unsigned int mesto) {
    Veza* veza = ulazneVeze.NaMestu(mesto);
    for (unsigned int i = 0; i < PORUKA_PO_VEZI && sacuvani == NULL; i++) {
        const uint8_t* podaci = NULL;
        uint32_t duzina = 0;
        Status status = veza->Primi(&podaci, &duzina);
        if (status == Status::Prazno) {
            return;
        }

        TipPoruke tip = TipPoruke::Odgovor;
        Zahtev zahtev = {};
        if (status != Status::Ok || ProcitajTip(podaci, duzina, &tip) != Status::Ok
            || tip != TipPoruke::Zahtev
            || ProcitajZahtev(podaci, duzina, &zahtev) != Status::Ok) {
            if (status != Status::Zatvoreno) {
                printf("Zatvara se ulazna veza zbog greske u prijemu\n");
            }
            ulazneVeze.Zatvori(mesto);
            return;
        }

        // Rok se racuna pre upisa u red, da bi i cekanje u redu trosilo budzet.
        ULONGLONG rok = IzracunajRok(zahtev);
        PrimljenZahtev* primljen =
            static_cast<PrimljenZahtev*>(calloc(1, sizeof(PrimljenZahtev)));
        if (primljen == NULL) {
            printf("Nema memorije, zahtev je odbacen\n");
            return;
        }
        primljen->zahtev = zahtev;
        primljen->posiljalac = ulazneVeze.Oznaka(mesto);
        primljen->rok = rok;
        InterlockedIncrement(&statistika.primljeno);
        sacuvani = primljen;
        DodajSacuvani();
    }
}

ULONGLONG ServerCvora::IzracunajRok(const Zahtev& zahtev) const {
    ULONGLONG sada = GetTickCount64();
    if (cvor->roditelj != NULL) {
        return sada + zahtev.preostaloMs;
    }
    const CvorStabla* cilj = konfiguracija->stablo.Nadji(zahtev.ciljniId);
    return cilj != NULL ? sada + PocetniBudzet(*konfiguracija, cvor, cilj) : sada;
}

void ServerCvora::DodajSacuvani() {
    Status status = red.Dodaj(sacuvani);
    if (status == Status::Puno) {
        return;
    }
    if (status != Status::Ok) {
        free(sacuvani);
    } else {
        LONG uRedu = static_cast<LONG>(red.BrojElemenata());
        if (uRedu > ProcitajBrojac(&statistika.najveciRed)) {
            InterlockedExchange(&statistika.najveciRed, uRedu); // menja ga samo Nit-Prijem
        }
    }
    sacuvani = NULL;
}

void ServerCvora::ObradiZahtev(const PrimljenZahtev& primljen) {
    if (cvor->brojDece == 0) {
        ObradiKaoPotrosac(primljen);
        return;
    }

    const Stablo& stablo = konfiguracija->stablo;
    const CvorStabla* cilj = stablo.Nadji(primljen.zahtev.ciljniId);
    if (cilj == NULL || (cilj != cvor && stablo.NadjiGranu(cvor, cilj->podaci.id) == NULL)) {
        PosaljiNepoznatCilj(primljen);
        return;
    }

    StanjeZahteva* stanje = new (std::nothrow) StanjeZahteva();
    ULONGLONG sada = GetTickCount64();
    if (stanje == NULL
        || stanje->Napravi(*konfiguracija, cvor, cilj, sada, primljen.rok) != Status::Ok) {
        printf("Nema memorije, zahtev je odbacen\n");
        delete stanje;
        return;
    }
    // Svaki cvor dodeljuje svoj broj, koji vazi samo u njegovoj mapi i na vezama sa decom. Brojevi
    // koje biraju posiljaoci mogu da se ponove: salju ih dva Izvora ili ponovo pokrenut roditelj.
    uint64_t interniId = static_cast<uint64_t>(InterlockedIncrement64(&poslednjiInterniId));
    stanje->interniId = interniId;
    stanje->originalniId = primljen.zahtev.requestId;
    stanje->posiljalac = primljen.posiljalac;

    if (stanje->Zavrsen()) {
        PosaljiRezultat(stanje); // rok je istekao dok je zahtev cekao u redu
        return;
    }

    // Upis u mapu ide pre slanja, jer bi odgovor deteta inace mogao da stigne pre upisa.
    // Od tog trenutka stanje moze da zavrsi i oslobodi druga nit, pa se ovde vise ne koristi.
    if (mapa.Dodaj(interniId, stanje) != Status::Ok) {
        printf("Zahtev nije upisan u mapu i odbacen je\n");
        delete stanje;
        return;
    }
    PosaljiDeci(primljen, interniId, cilj, sada);
}

void ServerCvora::PosaljiDeci(const PrimljenZahtev& primljen, uint64_t interniId,
                              const CvorStabla* cilj, ULONGLONG sada) {
    // Isto vreme koje je koristio StanjeZahteva::Napravi, pa su i rokovi dece isti.
    uint32_t preostalo = static_cast<uint32_t>(primljen.rok - sada);
    for (unsigned int i = 0; i < cvor->brojDece; i++) {
        const CvorStabla* dete = cvor->deca[i];
        if (cilj != cvor) {
            dete = konfiguracija->stablo.NadjiGranu(cvor, cilj->podaci.id);
        }
        VremeDeteta vreme = IzracunajVremeDeteta(*konfiguracija, dete, cilj, preostalo);
        if (vreme.saljeSe > 0) {
            Zahtev zahtev = { interniId, cilj != cvor ? cilj->podaci.id : dete->podaci.id,
                              vreme.saljeSe };
            uint8_t bafer[VELICINA_ZAHTEVA];
            UpisiZahtev(zahtev, bafer);
            if (vezeDece.Posalji(dete, bafer, sizeof(bafer)) != Status::Ok) {
                StanjeZahteva* zavrseno = NULL;
                mapa.Zakljucaj();
                StanjeZahteva* stanje = static_cast<StanjeZahteva*>(mapa.Nadji(interniId));
                if (stanje != NULL && stanje->OznaciNedostupno(dete) && stanje->Zavrsen()) {
                    mapa.Ukloni(interniId);
                    zavrseno = stanje;
                }
                mapa.Otkljucaj();
                if (zavrseno != NULL) {
                    PosaljiRezultat(zavrseno);
                }
            }
        }
        if (cilj != cvor) {
            return; // zahtev ide samo jednoj grani
        }
    }
}

void ServerCvora::ObradiKaoPotrosac(const PrimljenZahtev& primljen) {
    const CvorStabla* potrosac = NULL;
    OdlukaPotrosaca odluka = potrosaci.Primi(primljen.zahtev.ciljniId, primljen.zahtev.requestId,
                                             primljen.posiljalac, primljen.rok, &potrosac);
    if (potrosac == NULL) {
        PosaljiNepoznatCilj(primljen);
    } else if (odluka == OdlukaPotrosaca::OdgovoriOdmah) {
        PosaljiOdgovorPotrosaca(primljen.posiljalac, primljen.zahtev.requestId, potrosac);
    }
}

void ServerCvora::Kolektor() {
    SkupSoketa skup;
    while (!JeSignaliziran(krajObrade)) {
        skup.Isprazni();
        vezeDece.DodajUSkup(&skup);
        skup.Cekaj(vezeDece.ImaCeluPoruku() ? 0 : CEKANJE_SELECTA_MS);

        for (unsigned int i = 0; i < vezeDece.BrojVeza(); i++) {
            Veza* veza = vezeDece.NaMestu(i);
            if (veza == NULL) {
                continue;
            }
            bool ziva = OdrzavajVezu(veza, skup);
            if (ziva && (skup.MozeCitanje(veza->Soket()) || veza->ImaCeluPoruku())) {
                ziva = CitajOdgovore(i);
            }
            if (!ziva) {
                PrekiniVezuDece(i);
            }
        }
    }
}

bool ServerCvora::CitajOdgovore(unsigned int mesto) {
    Veza* veza = vezeDece.NaMestu(mesto);
    for (unsigned int i = 0; i < PORUKA_PO_VEZI; i++) {
        const uint8_t* podaci = NULL;
        uint32_t duzina = 0;
        Status status = veza->Primi(&podaci, &duzina);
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
        const CvorStabla* dete = konfiguracija->stablo.Nadji(odgovor.senderNodeId);
        bool ispravan = dete != NULL && vezeDece.KoristiVezu(dete, mesto);
        if (ispravan) {
            DodajOdgovor(dete, odgovor);
        }
        OslobodiOdgovor(&odgovor);
        if (!ispravan) {
            return false; // na ovoj vezi nema takvog deteta
        }
    }
    return true;
}

void ServerCvora::DodajOdgovor(const CvorStabla* dete, const Odgovor& odgovor) {
    bool prihvacen = false;
    StanjeZahteva* zavrseno = NULL;
    mapa.Zakljucaj();
    StanjeZahteva* stanje = static_cast<StanjeZahteva*>(mapa.Nadji(odgovor.requestId));
    if (stanje != NULL) {
        prihvacen = stanje->DodajOdgovor(dete, odgovor, GetTickCount64());
        if (stanje->Zavrsen()) {
            mapa.Ukloni(odgovor.requestId);
            zavrseno = stanje;
        }
    }
    mapa.Otkljucaj();

    if (!prihvacen) {
        InterlockedIncrement(&statistika.zakasnelih);
    }
    if (zavrseno != NULL) {
        PosaljiRezultat(zavrseno);
    }
}

void ServerCvora::PrekiniVezuDece(unsigned int mesto) {
    // Prvo se zatvara veza, pa se obilazi mapa. Zahtev koji se upise posle obilaska ne moze
    // da se posalje, pa ce dete kao nedostupno oznaciti radna nit.
    vezeDece.Zatvori(mesto);
    PrekidVeze prekid = { this, mesto, { NULL } };
    mapa.Obidji(ObidjiPrekid, &prekid);
    PosaljiRezultate(prekid.zavrseni);
}

Obilazak ServerCvora::ObidjiPrekid(uint64_t, void* vrednost, void* kontekst) {
    PrekidVeze* prekid = static_cast<PrekidVeze*>(kontekst);
    StanjeZahteva* stanje = static_cast<StanjeZahteva*>(vrednost);
    const CvorStabla* cvor = prekid->server->cvor;
    for (unsigned int i = 0; i < cvor->brojDece; i++) {
        if (prekid->server->vezeDece.KoristiVezu(cvor->deca[i], prekid->mesto)) {
            stanje->OznaciNedostupno(cvor->deca[i]);
        }
    }
    return PreuzmiAkoJeZavrseno(stanje, &prekid->zavrseni);
}

void ServerCvora::Tajmer() {
    while (WaitForSingleObject(krajObrade, KORAK_TAJMERA_MS) == WAIT_TIMEOUT) {
        ProveraRokova provera = { GetTickCount64(), { NULL } };
        mapa.Obidji(ObidjiRokove, &provera);
        PosaljiRezultate(provera.zavrseni);

        OdlozenOdgovor* odgovor = potrosaci.UzmiDospele(provera.sada);
        while (odgovor != NULL) {
            OdlozenOdgovor* sledeci = odgovor->sledeci;
            PosaljiOdgovorPotrosaca(odgovor->posiljalac, odgovor->requestId, odgovor->potrosac);
            free(odgovor);
            odgovor = sledeci;
        }
    }
}

Obilazak ServerCvora::ObidjiRokove(uint64_t, void* vrednost, void* kontekst) {
    ProveraRokova* provera = static_cast<ProveraRokova*>(kontekst);
    StanjeZahteva* stanje = static_cast<StanjeZahteva*>(vrednost);
    stanje->ProveriRokove(provera->sada);
    return PreuzmiAkoJeZavrseno(stanje, &provera->zavrseni);
}

Obilazak ServerCvora::PreuzmiAkoJeZavrseno(StanjeZahteva* stanje, ListaZavrsenih* lista) {
    if (!stanje->Zavrsen()) {
        return Obilazak::Zadrzi;
    }
    stanje->sledeci = lista->prvo;
    lista->prvo = stanje;
    return Obilazak::Ukloni;
}

void ServerCvora::PosaljiRezultate(const ListaZavrsenih& lista) {
    StanjeZahteva* stanje = lista.prvo;
    while (stanje != NULL) {
        StanjeZahteva* sledeci = stanje->sledeci;
        PosaljiRezultat(stanje);
        stanje = sledeci;
    }
}

void ServerCvora::PosaljiRezultat(StanjeZahteva* stanje) {
    Odgovor odgovor = {};
    stanje->PopuniOdgovor(&odgovor);
    PosaljiOdgovor(stanje->posiljalac, odgovor);
    delete stanje;
}

void ServerCvora::PosaljiOdgovorPotrosaca(const Posiljalac& posiljalac, uint64_t requestId,
                                          const CvorStabla* potrosac) {
    Odgovor odgovor = {};
    odgovor.requestId = requestId;
    odgovor.senderNodeId = potrosac->podaci.id;
    odgovor.status = StatusOdgovora::Potpun;
    odgovor.ukupanZbir = potrosac->podaci.potrosnja;
    PosaljiOdgovor(posiljalac, odgovor);
}

void ServerCvora::PosaljiNepoznatCilj(const PrimljenZahtev& primljen) {
    Odgovor odgovor = {};
    odgovor.requestId = primljen.zahtev.requestId;
    odgovor.senderNodeId = cvor->podaci.id;
    odgovor.status = StatusOdgovora::NepoznatCilj;
    PosaljiOdgovor(primljen.posiljalac, odgovor);
}

void ServerCvora::PosaljiOdgovor(const Posiljalac& posiljalac, const Odgovor& odgovor) {
    if (odgovor.status == StatusOdgovora::Potpun) {
        InterlockedIncrement(&statistika.potpunih);
    } else if (odgovor.status == StatusOdgovora::Delimican) {
        InterlockedIncrement(&statistika.delimicnih);
    } else {
        InterlockedIncrement(&statistika.nepoznatCilj);
    }

    uint32_t velicina = VelicinaOdgovora(odgovor);
    uint8_t* bafer = velicina > 0 ? static_cast<uint8_t*>(malloc(velicina)) : NULL;
    if (bafer == NULL || UpisiOdgovor(odgovor, bafer, velicina) != Status::Ok) {
        printf("Odgovor je prevelik ili nema memorije, pa nije poslat\n");
    } else {
        // Ako je posiljalac u medjuvremenu otisao, odgovor vise nikome ne treba.
        ulazneVeze.Posalji(posiljalac, bafer, velicina);
    }
    free(bafer);
}
