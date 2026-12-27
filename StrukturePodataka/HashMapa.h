#pragma once

#include <windows.h>
#include <stdint.h>

#include "Status.h"

/* Odluka funkcije obilaska o elementu koji je upravo dobila. */
enum class Obilazak {
    Zadrzi,
    Ukloni
};

/*
 * Funkcija koju HashMapa::Obidji poziva za svaki element. Ne sme da menja mapu.
 * kljuc, vrednost  - element mape
 * kontekst         - pokazivac prosledjen metodi Obidji
 */
typedef Obilazak (*FunkcijaObilaska)(uint64_t kljuc, void* vrednost, void* kontekst);

/*
 * Hash mapa kljuc (uint64) -> pokazivac, sa ulancavanjem i prosirivanjem na 75% popunjenosti.
 * Nije vlasnik podataka na koje vrednosti pokazuju.
 *
 * Svaka metoda sama zakljucava mapu. Kada vise koraka mora da bude nedeljivo (npr. nadji
 * stanje zahteva, izmeni ga i ukloni), pozivi se stavljaju izmedju Zakljucaj i Otkljucaj.
 */
class HashMapa {
public:
    HashMapa();

    /* Poziva Unisti. */
    ~HashMapa();

    HashMapa(const HashMapa&) = delete;
    HashMapa& operator=(const HashMapa&) = delete;

    /*
     * Zauzima tabelu. Poziva se pre ostalih metoda.
     * ocekivaniBroj  - ocekivan broj elemenata; tabela po potrebi raste i preko toga
     * Vraca Ok, NeispravanParametar (i kada je mapa vec napravljena) ili NemaMemorije.
     */
    Status Napravi(unsigned int ocekivaniBroj);

    /*
     * Dodaje novi element. Postojeci element se ne menja.
     * Vraca Ok, VecPostoji, NemaMemorije ili NeispravanParametar (vrednost je NULL).
     */
    Status Dodaj(uint64_t kljuc, void* vrednost);

    /* Vraca vrednost za kljuc, ili NULL ako kljuc ne postoji. */
    void* Nadji(uint64_t kljuc);

    /* Uklanja element i vraca njegovu vrednost, ili NULL ako kljuc ne postoji. */
    void* Ukloni(uint64_t kljuc);

    /*
     * Poziva funkciju za svaki element i uklanja one za koje ona vrati Obilazak::Ukloni.
     * Mapa je zakljucana tokom celog obilaska. Redosled nije odredjen.
     */
    void Obidji(FunkcijaObilaska funkcija, void* kontekst);

    /* Vraca trenutan broj elemenata. */
    unsigned int BrojElemenata();

    /* Zakljucava mapu za vise uzastopnih poziva. Ista nit sme da zakljuca vise puta. */
    void Zakljucaj();

    /* Otkljucava mapu. Poziva se tacno jednom za svaki Zakljucaj. */
    void Otkljucaj();

    /*
     * Oslobadja mapu. Poziva se tek kada je nijedna nit vise ne koristi. Podatke na koje
     * pokazuju preostale vrednosti oslobadja pozivalac, npr. preko Obidji.
     */
    void Unisti();

private:
    struct Element {
        uint64_t kljuc;
        void* vrednost;
        Element* sledeci;
    };

    /* Vraca lanac za kljuc u tabeli zadate velicine. */
    static unsigned int IndeksLanca(uint64_t kljuc, unsigned int brojLanaca);

    /* Vraca adresu pokazivaca na element sa zadatim kljucem, ili na NULL na kraju lanca. */
    Element** NadjiMesto(uint64_t kljuc);

    /* Udvostrucuje tabelu. Ako nema memorije, ostaje stara tabela. */
    void Prosiri();

    Element** lanci;
    unsigned int brojLanaca;    // uvek stepen dvojke
    unsigned int brojElemenata;
    bool napravljena;
    CRITICAL_SECTION pristup;   // stiti sva polja iznad
};
