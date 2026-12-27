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

/* Popunjava IPv4 adresu. Vraca false ako tekst nije ispravna adresa. */
static bool PopuniAdresu(const char* adresa, uint16_t port, sockaddr_in* rezultat) {
    if (adresa == NULL) {
        return false;
    }
    ZeroMemory(rezultat, sizeof(*rezultat));
    rezultat->sin_family = AF_INET;
    rezultat->sin_port = htons(port);
    return inet_pton(AF_INET, adresa, &rezultat->sin_addr) == 1;
}

/* Prebacuje soket u neblokirajuci rezim. */
static bool PostaviNeblokirajuci(SOCKET soket) {
    u_long rezim = 1;
    return ioctlsocket(soket, FIONBIO, &rezim) == 0;
}

/* Ceka da se zavrsi zapoceto povezivanje. Vraca true ako je veza uspostavljena. */
static bool SacekajPovezivanje(SOCKET soket, DWORD cekanjeMs) {
    fd_set zaPisanje;
    fd_set zaGresku;
    FD_ZERO(&zaPisanje);
    FD_ZERO(&zaGresku);
    FD_SET(soket, &zaPisanje);
    FD_SET(soket, &zaGresku); // neuspelo povezivanje se na Windows-u javlja ovde

    timeval vreme;
    vreme.tv_sec = static_cast<long>(cekanjeMs / 1000);
    vreme.tv_usec = static_cast<long>(cekanjeMs % 1000) * 1000;
    int spremnih = select(0, NULL, &zaPisanje, &zaGresku, &vreme);
    return spremnih > 0 && !FD_ISSET(soket, &zaGresku) && FD_ISSET(soket, &zaPisanje);
}

Status NapraviOsluskivac(const char* adresa, uint16_t port, SOCKET* soket) {
    sockaddr_in lokalna;
    if (soket == NULL || !PopuniAdresu(adresa, port, &lokalna)) {
        return Status::NeispravanParametar;
    }
    *soket = INVALID_SOCKET;

    SOCKET novi = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (novi == INVALID_SOCKET) {
        return Status::GreskaMreze;
    }

    // Drugi proces ne sme da zauzme isti port dok ovaj radi.
    BOOL ukljuceno = TRUE;
    bool uspeh = setsockopt(novi, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                            reinterpret_cast<const char*>(&ukljuceno), sizeof(ukljuceno)) == 0
                 && bind(novi, reinterpret_cast<const sockaddr*>(&lokalna), sizeof(lokalna)) == 0
                 && listen(novi, SOMAXCONN) == 0
                 && PostaviNeblokirajuci(novi);
    if (!uspeh) {
        closesocket(novi);
        return Status::GreskaMreze;
    }
    *soket = novi;
    return Status::Ok;
}

Status PrihvatiVezu(SOCKET osluskivac, SOCKET* novaVeza) {
    if (osluskivac == INVALID_SOCKET || novaVeza == NULL) {
        return Status::NeispravanParametar;
    }
    *novaVeza = INVALID_SOCKET;

    SOCKET nova = accept(osluskivac, NULL, NULL);
    if (nova == INVALID_SOCKET) {
        // WSAECONNRESET: klijent je odustao pre nego sto je veza prihvacena.
        int greska = WSAGetLastError();
        return greska == WSAEWOULDBLOCK || greska == WSAECONNRESET ? Status::Prazno
                                                                   : Status::GreskaMreze;
    }
    *novaVeza = nova;
    return Status::Ok;
}

Status PoveziSe(const char* adresa, uint16_t port, DWORD cekanjeMs, SOCKET* soket) {
    sockaddr_in udaljena;
    if (soket == NULL || port == 0 || !PopuniAdresu(adresa, port, &udaljena)) {
        return Status::NeispravanParametar;
    }
    *soket = INVALID_SOCKET;

    SOCKET novi = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (novi == INVALID_SOCKET) {
        return Status::GreskaMreze;
    }

    bool uspeh = PostaviNeblokirajuci(novi);
    if (uspeh
        && connect(novi, reinterpret_cast<const sockaddr*>(&udaljena), sizeof(udaljena)) != 0) {
        uspeh = WSAGetLastError() == WSAEWOULDBLOCK && SacekajPovezivanje(novi, cekanjeMs);
    }
    if (!uspeh) {
        closesocket(novi);
        return Status::GreskaMreze;
    }
    *soket = novi;
    return Status::Ok;
}
