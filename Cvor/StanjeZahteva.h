#pragma once

#include <windows.h>
#include <stdint.h>

#include "Konfiguracija.h"
#include "Poruke.h"
#include "Posiljalac.h"
#include "Status.h"

/*
 * Stanje jednog zahteva u cvoru koji ima decu: koja deca jos nisu odgovorila, njihovi rokovi,
 * delimican zbir, zbirovi po delovima i potrosaci koji nisu odgovorili.
 *
 * Klasa nema svoje zakljucavanje. Dok je stanje u mapi, koristi se samo dok je mapa zakljucana,
 * a posle uklanjanja iz mape pripada niti koja ga je uklonila.
 */
class StanjeZahteva {
public:
    StanjeZahteva();
    ~StanjeZahteva();

    StanjeZahteva(const StanjeZahteva&) = delete;
    StanjeZahteva& operator=(const StanjeZahteva&) = delete;

    /*
     * Priprema stanje. Deca za koju nema dovoljno vremena odmah se beleze kao nedostupna.
     * cvor  - cvor koji obradjuje zahtev, ima decu
     * cilj  - trazeni deo, sam cvor ili neki cvor ispod njega
     * sada  - trenutno vreme (GetTickCount64)
     * rok   - vreme do kada cvor mora da posalje odgovor
     * Vraca Ok ili NemaMemorije. Poziva se jednom.
     */
    Status Napravi(const Konfiguracija& konfiguracija, const CvorStabla* cvor,
                   const CvorStabla* cilj, ULONGLONG sada, ULONGLONG rok);

    /*
     * Dodaje odgovor deteta. Neispravan odgovor se racuna kao da dete nije dostupno.
     * Pre toga proverava rokove, jer odgovor moze da stigne posle roka, a pre nego sto je
     * Tajmer nit to primetila.
     * dete  - neposredno dete cvora
     * sada  - trenutno vreme (GetTickCount64)
     * Vraca false ako se odgovor tog deteta vise ne ceka (zakasneo ili ponovljen). Zahtev i
     * tada moze da postane zavrsen, zbog isteklih rokova.
     */
    bool DodajOdgovor(const CvorStabla* dete, const Odgovor& odgovor, ULONGLONG sada);

    /*
     * Belezi da dete nece odgovoriti. Svi trazeni potrosaci ispod njega postaju neodgovoreni.
     * Vraca false ako se odgovor tog deteta vise ne ceka.
     */
    bool OznaciNedostupno(const CvorStabla* dete);

    /* Belezi kao nedostupnu svu decu kojima je istekao rok, ili svu ako je istekao rok zahteva. */
    void ProveriRokove(ULONGLONG sada);

    /* Vraca true kada se vise ne ceka nijedno dete. */
    bool Zavrsen() const;

    /*
     * Popunjava odgovor za roditelja. Nizovi u odgovoru pripadaju ovom objektu i vaze dok on
     * postoji. Poziva se kada je zahtev zavrsen.
     */
    void PopuniOdgovor(Odgovor* odgovor);

    uint64_t interniId;         // kljuc u mapi i requestId prema deci
    uint64_t originalniId;      // requestId koji se vraca posiljaocu
    Posiljalac posiljalac;
    StanjeZahteva* sledeci;     // za povezivanje zavrsenih zahteva u listu

private:
    /* Vraca mesto deteta u nizu rokovi, ili -1 ako se njegov odgovor ne ceka. */
    int NadjiDete(const CvorStabla* dete) const;

    /* Vraca cvor ciji se potrosaci traze od deteta: samo dete, ili cilj ako je on dublje. */
    const CvorStabla* TrazenoOd(const CvorStabla* dete) const;

    /* Dodaje dete na mestu indeks medju nedostupne. */
    void ZabeleziNedostupno(unsigned int indeks);

    const CvorStabla* cvor;
    const CvorStabla* cilj;
    ULONGLONG rok;

    const CvorStabla* const* deca;  // deca kojima se zahtev salje
    ULONGLONG* rokovi;              // rok svakog deteta, ili 0 ako se vise ne ceka
    unsigned int brojDece;
    unsigned int preostaloDece;
    ULONGLONG najranijiRok;         // nijedan rok nije pre ovog vremena
    const CvorStabla* grana;        // jedino dete kada je cilj ispod cvora

    uint64_t zbir;
    DeoRezultata* delovi;           // ako je cvor sam trazeni deo, prvi je njegov
    uint32_t brojDelova;
    uint32_t* neodgovoreni;
    uint32_t brojNeodgovorenih;
};
