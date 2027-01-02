#pragma once

#include <winsock2.h>
#include <stdint.h>

#include "SkupSoketa.h"
#include "Stablo.h"
#include "Status.h"
#include "Veza.h"

/*
 * Stalne veze cvora ka njegovoj deci. Deca sa istom adresom i portom dele jednu vezu.
 *
 * Vlasnik je Nit-Kolektor, a dok ona ne pocne sa radom, nit koja povezuje cvor. Metodu
 * Posalji sme da pozove bilo koja nit, a ostale samo vlasnik.
 */
class VezeDece {
public:
    VezeDece();

    /* Zatvara sve veze. Nijedna nit vise ne sme da koristi objekat. */
    ~VezeDece();

    VezeDece(const VezeDece&) = delete;
    VezeDece& operator=(const VezeDece&) = delete;

    /*
     * Odredjuje koje dete koristi koju vezu. Jos se ne povezuje.
     * cvor  - cvor cija su to deca
     * Vraca Ok, NemaMemorije ili NeispravanParametar (vise veza nego sto select() prati).
     */
    Status Napravi(const CvorStabla* cvor);

    /*
     * Povezuje se sa svom decom. Neuspele pokusaje ponavlja dok ne istekne cekanjeMs, sto je
     * granica za ceo poziv, bez obzira na broj veza. U svakom prolazu preostalo vreme se deli
     * na veze koje jos nisu probane, da nedostupna deca ne bi potrosila vreme ostaloj.
     * prekid  - dogadjaj koji ranije zavrsava cekanje
     * Vraca broj veza koje nisu uspostavljene.
     */
    unsigned int PoveziSve(DWORD cekanjeMs, HANDLE prekid);

    /* Dodaje u skup sve otvorene veze. */
    void DodajUSkup(SkupSoketa* skup);

    /* Vraca broj veza, otvorenih i zatvorenih. Deca sa istom adresom i portom dele vezu. */
    unsigned int BrojVeza() const;

    /* Vraca vezu po rednom broju, od 0 do BrojVeza() - 1, ili NULL ako nije otvorena. */
    Veza* NaMestu(unsigned int mesto);

    /* Vraca true ako dete koristi vezu sa zadatim rednim brojem. */
    bool KoristiVezu(const CvorStabla* dete, unsigned int mesto) const;

    /* Zatvara vezu. Posle toga Posalji za svu decu na njoj vraca Zatvoreno. */
    void Zatvori(unsigned int mesto);

    /* Vraca true ako bar jedna veza ima celu poruku koja je vec procitana sa soketa. */
    bool ImaCeluPoruku() const;

    /* Salje celu poruku detetu. Nikad ne ceka. Vraca isto sto i Veza::Posalji. */
    Status Posalji(const CvorStabla* dete, const uint8_t* podaci, uint32_t duzina);

private:
    /* Pokusava jednom da se poveze. Vraca true ako je veza uspostavljena. */
    bool Povezi(unsigned int mesto, DWORD cekanjeMs);

    const CvorStabla* cvor;
    Veza* veze;
    const CvorStabla** predstavnici;    // za svaku vezu jedno dete, zbog adrese i porta
    unsigned int brojVeza;
    unsigned int* vezaDeteta;           // redni broj deteta -> redni broj veze
};
