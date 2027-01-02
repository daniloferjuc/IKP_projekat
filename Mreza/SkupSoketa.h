#pragma once

#include <winsock2.h>

#include "Veza.h"

/* Posle ovoliko vremena bez napretka u slanju veza se zatvara. */
const DWORD NAJDUZI_ZASTOJ_MS = 5000;

/*
 * Skup soketa koje jedna nit prati preko select(). Pre svakog cekanja se prazni i ponovo puni.
 */
class SkupSoketa {
public:
    SkupSoketa();

    /* Izbacuje sve sokete. */
    void Isprazni();

    /* Dodaje soket kome se prati da li ima podataka za citanje. */
    void DodajZaCitanje(SOCKET soket);

    /* Dodaje soket veze: uvek za pisanje ako ima neposlatih bajtova, a za citanje po izboru. */
    void DodajVezu(Veza* veza, bool zaCitanje);

    /*
     * Ceka da bar jedan soket bude spreman, najduze cekanjeMs. Ako je skup prazan, samo ceka.
     * Posle toga MozeCitanje i MozePisanje vracaju koji soketi su spremni.
     */
    void Cekaj(DWORD cekanjeMs);

    /* Vraca true ako je poslednje cekanje pokazalo da soket ima sta da se procita. */
    bool MozeCitanje(SOCKET soket) const;
    /* Vraca true ako je poslednje cekanje pokazalo da soket moze da primi jos bajtova. */
    bool MozePisanje(SOCKET soket) const;

private:
    fd_set zaCitanje;
    fd_set zaPisanje;
    unsigned int brojSoketa;        // koliko puta je neki soket dodat
};

/*
 * Posao vlasnika veze posle svakog cekanja: salje ostatak ako soket moze da ga primi.
 * Vraca false ako vezu treba zatvoriti, jer je prekinuta ili slanje predugo stoji.
 */
bool OdrzavajVezu(Veza* veza, const SkupSoketa& skup);
