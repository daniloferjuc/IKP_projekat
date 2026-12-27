#pragma once

#include <windows.h>

#include "Status.h"

/*
 * Red poruka (FIFO) nad nizom fiksne velicine, za vise proizvodjaca i vise potrosaca.
 * Cuva samo pokazivace i nije vlasnik podataka na koje oni pokazuju.
 * Niz stiti kriticna sekcija, a semafor javlja nitima koje cekaju da ima elemenata.
 */
class KruzniBafer {
public:
    KruzniBafer();

    /* Poziva Unisti. */
    ~KruzniBafer();

    KruzniBafer(const KruzniBafer&) = delete;
    KruzniBafer& operator=(const KruzniBafer&) = delete;

    /*
     * Zauzima memoriju i pravi objekte za sinhronizaciju. Poziva se pre ostalih metoda.
     * kapacitet  - najveci broj elemenata, veci od 0
     * Vraca Ok, NeispravanParametar (i kada je bafer vec napravljen), NemaMemorije
     * ili GreskaSistema.
     */
    Status Napravi(unsigned int kapacitet);

    /*
     * Dodaje element na kraj reda. Nikad ne ceka na slobodno mesto.
     * element  - pokazivac koji se cuva, ne sme biti NULL
     * Vraca Ok, Puno, Zatvoreno ili NeispravanParametar.
     */
    Status Dodaj(void* element);

    /*
     * Uzima element sa pocetka reda. Ako je red prazan, ceka.
     * element    - ovde se upisuje uzeti pokazivac
     * cekanjeMs  - najduze cekanje u milisekundama, ili INFINITE
     * Vraca Ok, Prazno (isteklo cekanje), Zatvoreno (red je zatvoren i vise nema
     * elemenata), NeispravanParametar ili GreskaSistema.
     */
    Status Uzmi(void** element, DWORD cekanjeMs);

    /*
     * Zabranjuje dodavanje i budi sve niti koje cekaju u Uzmi. Elementi koji su vec
     * u redu mogu da se uzmu i posle zatvaranja.
     */
    void Zatvori();

    /* Vraca trenutan broj elemenata u redu. */
    unsigned int BrojElemenata();

    /*
     * Oslobadja memoriju i handle-ove. Poziva se tek kada nijedna nit vise ne koristi
     * red. Podatke na koje pokazuju preostali elementi oslobadja pozivalac.
     */
    void Unisti();

private:
    void** elementi;
    unsigned int kapacitet;
    unsigned int pocetak;       // indeks najstarijeg elementa
    unsigned int brojElemenata;
    bool zatvoren;
    bool napravljen;

    CRITICAL_SECTION pristup;   // stiti sva polja iznad
    HANDLE imaElemenata;        // semafor, vrednost je broj elemenata koji cekaju nit
    HANDLE zatvaranje;          // dogadjaj koji ostaje signaliziran posle Zatvori
};
