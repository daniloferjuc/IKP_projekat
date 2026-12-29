#pragma once

#include <winsock2.h>
#include <stdint.h>

#include "Status.h"

/* Najveci broj neposlatih bajtova jedne veze, 16 MiB. */
const uint32_t NAJVECI_IZLAZNI_BAFER = 16 * 1024 * 1024;

/* Broj bajtova koje su poslale i primile sve veze u ovom procesu, od njegovog pokretanja. */
struct Saobracaj {
    uint64_t poslato;
    uint64_t primljeno;
};

/* Vraca trenutni saobracaj. Sme da je pozove bilo koja nit. */
Saobracaj UkupanSaobracaj();

/*
 * Jedna stalna TCP veza preko koje se salju i primaju cele poruke, bez blokiranja.
 *
 * Svaka veza ima jednu nit-vlasnika, koja je prati preko select() (u cvoru je to Nit-Prijem ili
 * Nit-Kolektor). Samo vlasnik poziva Preuzmi, Primi, ImaCeluPoruku, PosaljiOstatak i Zatvori.
 * Posalji, CekaSlanje, SlanjeZastalo, Prekini i JePrekinuta sme da pozove bilo koja nit.
 */
class Veza {
public:
    Veza();

    /* Poziva Zatvori. Nijedna nit vise ne sme da koristi vezu. */
    ~Veza();

    Veza(const Veza&) = delete;
    Veza& operator=(const Veza&) = delete;

    /*
     * Preuzima povezan soket i podesava ga za rad. Od tada ga zatvara ova klasa, a ako metoda
     * ne uspe, zatvara ga pozivalac.
     * Vraca Ok, NeispravanParametar (i kada veza vec ima soket), NemaMemorije ili GreskaMreze.
     */
    Status Preuzmi(SOCKET noviSoket);

    /*
     * Vraca sledecu celu poruku, ako je stigla. Nikad ne ceka.
     *
     * Jednim citanjem sa soketa moze da stigne vise poruka. Zato se poziva u petlji dok ne vrati
     * Prazno. Ako se petlja prekine ranije, select() ne mora ponovo da javi da ima podataka, pa
     * pre sledeceg cekanja treba proveriti ImaCeluPoruku.
     *
     * podaci  - tip i telo poruke; vaze do sledeceg poziva metoda Primi, Preuzmi ili Zatvori
     * duzina  - broj bajtova na adresi podaci
     * Vraca:
     *   Ok
     *   Prazno            - nema cele poruke; delimicno primljena se cuva za sledeci poziv
     *   Zatvoreno         - druga strana je zatvorila vezu ili je veza prekinuta
     *   NeispravanFormat  - polje duzina nije ispravno, vezu treba zatvoriti
     *   NemaMemorije, GreskaMreze
     */
    Status Primi(const uint8_t** podaci, uint32_t* duzina);

    /* Vraca true ako sledeci Primi moze odmah da vrati poruku, bez citanja sa soketa. */
    bool ImaCeluPoruku() const;

    /*
     * Salje celu poruku. Sto soket ne primi odmah, ostaje u izlaznom baferu, pa ova metoda
     * nikad ne ceka drugu stranu. Poruke iz vise niti se ne mesaju.
     * Vraca:
     *   Ok
     *   NeispravanParametar
     *   Zatvoreno                  - veza je zatvorena ili prekinuta
     *   Puno, NemaMemorije, GreskaMreze  - veza je prekinuta, vlasnik treba da je zatvori
     */
    Status Posalji(const uint8_t* podaci, uint32_t duzina);

    /*
     * Salje ono sto je ostalo u izlaznom baferu. Vlasnik je poziva kada select() javi da u
     * soket moze da se pise.
     * Vraca Ok, Zatvoreno ili GreskaMreze (veza je prekinuta).
     */
    Status PosaljiOstatak();

    /* Vraca true ako ima neposlatih bajtova, pa soket treba pratiti i za pisanje. */
    bool CekaSlanje();

    /* Vraca true ako vec granicaMs milisekundi ima neposlatih bajtova, a nijedan nije poslat. */
    bool SlanjeZastalo(DWORD granicaMs);

    /*
     * Prekida vezu, ali ne zatvara soket, jer ga vlasnik mozda upravo koristi u select().
     * Posle toga Primi i Posalji vracaju Zatvoreno.
     */
    void Prekini();

    /*
     * Vraca true ako je veza prekinuta, a jos nije zatvorena. Vlasnik ovo proverava posle
     * svakog select(), i tada poziva Zatvori.
     */
    bool JePrekinuta();

    /* Zatvara soket i oslobadja bafere. Posle toga Posalji vraca Zatvoreno. */
    void Zatvori();

    /* Vraca soket za select(), ili INVALID_SOCKET. Poziva je samo vlasnik. */
    SOCKET Soket() const;

private:
    /* Isto kao Prekini, kada je kriticna sekcija vec zauzeta. */
    void PrekiniZakljucano();

    /*
     * Predaje soketu koliko moze da primi. Kriticna sekcija mora biti zauzeta.
     * poslato  - broj predatih bajtova
     * Vraca false ako je veza pukla.
     */
    bool PredajSoketu(const uint8_t* podaci, uint32_t duzina, uint32_t* poslato);

    /* Dodaje bajtove na kraj izlaznog bafera. Kriticna sekcija mora biti zauzeta. */
    Status DodajUIzlazni(const uint8_t* podaci, uint32_t duzina);

    /* Obezbedjuje da u ulazni bafer stane poruka od potrebno bajtova. */
    Status PripremiUlazni(uint32_t potrebno);

    /* Cita polje duzina poruke koja je na redu. Vraca false ako nije stiglo celo. */
    bool ProcitajDuzinu(uint32_t* duzina) const;

    SOCKET soket;

    // Ulazni bafer koristi samo vlasnik. Neprocitani bajtovi su od ulazPocetak do ulazKraj.
    uint8_t* ulaz;
    uint32_t ulazKapacitet;
    uint32_t ulazPocetak;
    uint32_t ulazKraj;

    // Izlazni bafer. Neposlati bajtovi su od izlazPocetak do izlazKraj.
    uint8_t* izlaz;
    uint32_t izlazKapacitet;
    uint32_t izlazPocetak;
    uint32_t izlazKraj;
    ULONGLONG poslednjiNapredak;    // kada je poslednji put nesto poslato
    bool prekinuta;

    CRITICAL_SECTION slanje;        // stiti izlazni bafer, prekinuta i zatvaranje soketa
};
