#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>

#include "Status.h"

/*
 * Pokrece WinSock 2.2. Poziva se jednom, pre bilo kog rada sa soketima.
 * Vraca Status::Ok ili Status::GreskaMreze.
 */
Status MrezaPokreni();

/*
 * Zavrsava rad sa WinSock-om. Poziva se jednom, posle uspesnog MrezaPokreni
 * i tek kada su svi soketi zatvoreni.
 */
void MrezaUgasi();
