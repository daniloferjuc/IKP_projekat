#ifdef _DEBUG
#define _CRTDBG_MAP_ALLOC
#include <stdlib.h>
#include <crtdbg.h>
#endif

#include <string.h>

#include "Status.h"
#include "TestOkvir.h"
#include "Testovi.h"

/* Svaki status mora imati svoj naziv, a nepoznata vrednost ne sme da srusi program. */
static void TestStatusTekst() {
    PROVERI(strcmp(StatusTekst(Status::Ok), "Ok") == 0);
    PROVERI(strcmp(StatusTekst(Status::Puno), "Puno") == 0);
    PROVERI(strcmp(StatusTekst(Status::GreskaMreze), "Greska mreze") == 0);
    PROVERI(strcmp(StatusTekst(static_cast<Status>(1000)), "Nepoznat status") == 0);
}

/* Pokrece sve testove. Izlazni kod je 0 samo ako su svi prosli. */
int main() {
#ifdef _DEBUG
    // Pri izlasku iz programa ispisuje curenje memorije u Output prozor.
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

    PokreniTest("Status: naziv statusa", TestStatusTekst);
    TestoviKruznogBafera();
    TestoviHashMape();
    TestoviStabla();
    TestoviKonfiguracije();
    TestoviPoruka();
    TestoviVeze();
    TestoviStanjaZahteva();
    TestoviSistema();
    TestoviKlijenta();

    return IspisiRezultat() == 0 ? 0 : 1;
}
