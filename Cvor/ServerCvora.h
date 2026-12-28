#pragma once

#include <winsock2.h>
#include <stdint.h>

#include "HashMapa.h"
#include "Konfiguracija.h"
#include "KruzniBafer.h"
#include "Poruke.h"
#include "Posiljalac.h"
#include "Potrosaci.h"
#include "StanjeZahteva.h"
#include "Status.h"
#include "UlazneVeze.h"
#include "VezeDece.h"

const unsigned int NAJVISE_RADNIKA = 32;

/* Podesavanja koja ne zavise od topologije. */
struct PodesavanjaCvora {
    unsigned int brojRadnika = 8;           // od 1 do NAJVISE_RADNIKA
    unsigned int kapacitetReda = 1024;
    DWORD cekanjeDeceMs = 30000;            // koliko se najduze ceka povezivanje sa decom
};

/* Brojaci za ispis pri gasenju i za testove. */
struct StatistikaCvora {
    LONG primljeno;
    LONG potpunih;
    LONG delimicnih;
    LONG nepoznatCilj;
    LONG zakasnelih;               // odgovori dece koji su ignorisani
    LONG najveciRed;               // najvise zahteva u redu odjednom
};

/*
 * Jedan cvor stabla: koren, medjucvor ili proces sa potrosacima.
 *
 * Niti:
 *   Nit-Prijem    - prihvata veze, cita zahteve i stavlja ih u red
 *   radne niti    - uzimaju zahteve iz reda, upisuju ih u mapu i salju deci; ne cekaju odgovore
 *   Nit-Kolektor  - cita odgovore dece i zavrsava zahteve (samo ako cvor ima decu)
 *   Tajmer nit    - zavrsava zahteve kojima je istekao rok i salje odgovore usporenih potrosaca
 *
 * Zahtev zavrsava nit koja ga ukloni iz mape. To moze da uradi samo jedna, pa se odgovor salje
 * tacno jednom, i to tek posle otkljucavanja mape.
 *
 * Redosled poziva: Napravi, po potrebi PodesiPotrosaca, Pokreni, Zaustavi.
 */
class ServerCvora {
public:
    ServerCvora();

    /* Poziva Zaustavi. */
    ~ServerCvora();

    ServerCvora(const ServerCvora&) = delete;
    ServerCvora& operator=(const ServerCvora&) = delete;

    /*
     * Zauzima resurse i pocinje da osluskuje, ali jos ne obradjuje zahteve.
     * konfiguracija  - mora da postoji dok postoji i ovaj objekat
     * id             - ID cvora
     * Vraca Ok, NijePronadjeno (nema cvora sa tim ID-jem), NeispravanParametar, NemaMemorije,
     * GreskaSistema ili GreskaMreze (npr. port je zauzet).
     */
    Status Napravi(const Konfiguracija& konfiguracija, uint32_t id,
                   const PodesavanjaCvora& podesavanja);

    /*
     * Usporava ili iskljucuje potrosaca iz ovog procesa. Poziva se pre metode Pokreni.
     * Parametri i rezultat su isti kao kod Potrosaci::Podesi.
     */
    Status PodesiPotrosaca(uint32_t id, DWORD kasnjenjeMs, bool iskljucen);

    /*
     * Povezuje se sa decom i pokrece niti. Dete sa kojim veza nije uspostavljena racuna se kao
     * nedostupno, a cvor radi sa ostalom.
     * prekid  - dogadjaj koji ranije zavrsava povezivanje sa decom
     * Vraca Ok ili GreskaSistema.
     */
    Status Pokreni(HANDLE prekid);

    /*
     * Uredno gasi cvor: prestaje da prima zahteve, zavrsava one koje je primio, salje njihove
     * odgovore i ceka da se zavrse sve niti. Odlozen odgovor potrosaca se salje u svoje vreme,
     * osim ako bi stigao posle roka; takav se odbacuje. Sme da se pozove vise puta.
     */
    void Zaustavi();

    /* Vraca trenutne brojace. Sme da je pozove bilo koja nit, u bilo kom trenutku. */
    StatistikaCvora Statistika();

private:
    /* Zahtev koji ceka u redu. Rok je izracunat cim je zahtev primljen. */
    struct PrimljenZahtev {
        Zahtev zahtev;
        Posiljalac posiljalac;
        ULONGLONG rok;
    };

    /* Zavrsena stanja koja su uklonjena iz mape, a odgovor jos nije poslat. */
    struct ListaZavrsenih {
        StanjeZahteva* prvo;
    };

    /* Podaci za obilazak mape kada se prekine veza sa decom. */
    struct PrekidVeze {
        ServerCvora* server;
        unsigned int mesto;
        ListaZavrsenih zavrseni;
    };

    /* Podaci za obilazak mape kada se proveravaju rokovi. */
    struct ProveraRokova {
        ULONGLONG sada;
        ListaZavrsenih zavrseni;
    };

    static DWORD WINAPI NitPrijem(LPVOID parametar);
    static DWORD WINAPI NitRadnik(LPVOID parametar);
    static DWORD WINAPI NitKolektor(LPVOID parametar);
    static DWORD WINAPI NitTajmer(LPVOID parametar);

    // Nit-Prijem
    void Prijem();
    void CitajZahteve(unsigned int mesto);
    ULONGLONG IzracunajRok(const Zahtev& zahtev) const;
    /* Stavlja sacuvani zahtev u red. Ako je red pun, zahtev ostaje sacuvan. */
    void DodajSacuvani();

    // Radne niti
    void ObradiZahtev(const PrimljenZahtev& primljen);
    void ObradiKaoPotrosac(const PrimljenZahtev& primljen);
    void PosaljiDeci(const PrimljenZahtev& primljen, uint64_t interniId, const CvorStabla* cilj,
                     ULONGLONG sada);

    // Nit-Kolektor
    void Kolektor();
    /* Cita odgovore sa jedne veze. Vraca false ako vezu treba zatvoriti. */
    bool CitajOdgovore(unsigned int mesto);
    void DodajOdgovor(const CvorStabla* dete, const Odgovor& odgovor);
    void PrekiniVezuDece(unsigned int mesto);

    // Tajmer nit
    void Tajmer();

    static Obilazak ObidjiPrekid(uint64_t kljuc, void* vrednost, void* kontekst);
    static Obilazak ObidjiRokove(uint64_t kljuc, void* vrednost, void* kontekst);

    /* Ako je stanje zavrseno, dodaje ga u listu i vraca Ukloni. */
    static Obilazak PreuzmiAkoJeZavrseno(StanjeZahteva* stanje, ListaZavrsenih* lista);

    /* Salje odgovor za zavrseno stanje i oslobadja ga. Mapa ne sme biti zakljucana. */
    void PosaljiRezultat(StanjeZahteva* stanje);
    void PosaljiRezultate(const ListaZavrsenih& lista);
    void PosaljiOdgovorPotrosaca(const Posiljalac& posiljalac, uint64_t requestId,
                                 const CvorStabla* potrosac);
    void PosaljiNepoznatCilj(const PrimljenZahtev& primljen);
    void PosaljiOdgovor(const Posiljalac& posiljalac, const Odgovor& odgovor);

    const Konfiguracija* konfiguracija;
    const CvorStabla* cvor;
    PodesavanjaCvora podesavanja;

    KruzniBafer red;                        // PrimljenZahtev*
    HashMapa mapa;                          // interni requestId -> StanjeZahteva*
    UlazneVeze ulazneVeze;
    VezeDece vezeDece;
    Potrosaci potrosaci;
    StatistikaCvora statistika;             // menja se i cita samo preko Interlocked funkcija

    PrimljenZahtev* sacuvani;               // zahtev za koji nije bilo mesta u redu
    volatile LONGLONG poslednjiInterniId;   // koristi samo koren

    HANDLE gasenje;                         // dogadjaj: ne primaju se novi zahtevi
    HANDLE prijemZavrsen;                   // dogadjaj: Nit-Prijem vise nista ne dodaje u red
    HANDLE krajObrade;                      // dogadjaj: Nit-Kolektor i Tajmer nit se zavrsavaju
    HANDLE krajSlanja;                      // dogadjaj: vise nema novih odgovora, samo ostataka
    HANDLE nitPrijem;
    HANDLE nitKolektor;
    HANDLE nitTajmer;
    HANDLE radnici[NAJVISE_RADNIKA];
    unsigned int brojRadnika;               // broj pokrenutih radnih niti
};
