#pragma once

#include <winsock2.h>
#include <stdint.h>

#include "Posiljalac.h"
#include "SkupSoketa.h"
#include "Status.h"
#include "Veza.h"

const unsigned int NAJVISE_ULAZNIH_VEZA = 256;

/*
 * Veze koje je cvor prihvatio: od roditelja, a kod korena od Izvora.
 *
 * Vlasnik je Nit-Prijem. Metodu Posalji sme da pozove bilo koja nit, a ostale samo vlasnik.
 * Odgovor se salje po oznaci posiljaoca, pa ne moze da ode novoj vezi koja je u medjuvremenu
 * dobila isto mesto.
 */
class UlazneVeze {
public:
    UlazneVeze();

    /* Zatvara sve sokete. Nijedna nit vise ne sme da koristi objekat. */
    ~UlazneVeze();

    UlazneVeze(const UlazneVeze&) = delete;
    UlazneVeze& operator=(const UlazneVeze&) = delete;

    /* Pocinje da osluskuje. Vraca isto sto i NapraviOsluskivac. */
    Status Napravi(const char* adresa, uint16_t port);

    /*
     * Dodaje u skup sve veze koje treba pratiti.
     * primaZahteve  - false kada se novi zahtevi trenutno ne citaju
     * primaVeze     - false kada se nove veze vise ne prihvataju
     */
    void DodajUSkup(SkupSoketa* skup, bool primaZahteve, bool primaVeze);

    /* Prihvata sve veze koje cekaju. Ako nema slobodnog mesta, nova veza se odmah zatvara. */
    void PrihvatiNove(const SkupSoketa& skup);

    /* Vraca vezu na zadatom mestu, ili NULL ako je mesto slobodno. */
    Veza* NaMestu(unsigned int mesto);

    /* Vraca oznaku za zahtev koji je stigao sa veze na zadatom mestu. */
    Posiljalac Oznaka(unsigned int mesto) const;

    /* Zatvara vezu i oslobadja mesto. Odgovori koji joj jos nisu poslati se odbacuju. */
    void Zatvori(unsigned int mesto);

    /* Vraca true ako bar jedna veza ima celu poruku koja je vec procitana sa soketa. */
    bool ImaCeluPoruku() const;

    /* Vraca true ako bar jedna veza ima neposlatih bajtova. */
    bool ImaNeposlatog();

    /*
     * Salje celu poruku posiljaocu. Nikad ne ceka.
     * Vraca Zatvoreno ako ta veza vise ne postoji, inace isto sto i Veza::Posalji.
     */
    Status Posalji(const Posiljalac& posiljalac, const uint8_t* podaci, uint32_t duzina);

private:
    struct Mesto {
        Veza veza;
        uint32_t generacija;
        CRITICAL_SECTION zastita;   // da se generacija ne promeni izmedju provere i slanja
    };

    SOCKET osluskivac;
    Mesto mesta[NAJVISE_ULAZNIH_VEZA];
};
