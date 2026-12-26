#include "Mreza.h"

#include <stdio.h>

Status MrezaPokreni() {
    WSADATA podaci;
    int greska = WSAStartup(MAKEWORD(2, 2), &podaci);
    if (greska != 0) {
        printf("WSAStartup nije uspeo, greska: %d\n", greska);
        return Status::GreskaMreze;
    }

    // WSAStartup uspeva i kada sistem podrzava samo stariju verziju.
    if (podaci.wVersion != MAKEWORD(2, 2)) {
        printf("WinSock 2.2 nije dostupan\n");
        WSACleanup();
        return Status::GreskaMreze;
    }
    return Status::Ok;
}

void MrezaUgasi() {
    WSACleanup();
}
