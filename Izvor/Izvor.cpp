#ifdef _DEBUG
#define _CRTDBG_MAP_ALLOC
#include <stdlib.h>
#include <crtdbg.h>
#endif

#include <stdio.h>

#include "Mreza.h"

/* Klijent koji korenu salje zahteve za proracun potrosnje. Za sada samo pokrece i gasi mrezu. */
int main() {
#ifdef _DEBUG
    // Pri izlasku iz programa ispisuje curenje memorije u Output prozor.
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

    if (MrezaPokreni() != Status::Ok) {
        return 1;
    }

    printf("Izvor: mreza je pokrenuta\n");

    MrezaUgasi();
    return 0;
}
