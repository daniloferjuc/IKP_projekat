#include "SkupSoketa.h"

SkupSoketa::SkupSoketa() : brojSoketa(0) {
    Isprazni();
}

void SkupSoketa::Isprazni() {
    FD_ZERO(&zaCitanje);
    FD_ZERO(&zaPisanje);
    brojSoketa = 0;
}

void SkupSoketa::DodajZaCitanje(SOCKET soket) {
    FD_SET(soket, &zaCitanje);
    brojSoketa++;
}

void SkupSoketa::DodajVezu(Veza* veza, bool pratiCitanje) {
    if (veza->Soket() == INVALID_SOCKET) {
        return;
    }
    if (pratiCitanje) {
        DodajZaCitanje(veza->Soket());
    }
    if (veza->CekaSlanje()) {
        FD_SET(veza->Soket(), &zaPisanje);
        brojSoketa++;
    }
}

void SkupSoketa::Cekaj(DWORD cekanjeMs) {
    // select() na Windows-u vraca gresku ako nema nijednog soketa.
    if (brojSoketa == 0) {
        Sleep(cekanjeMs);
        return;
    }
    timeval vreme;
    vreme.tv_sec = static_cast<long>(cekanjeMs / 1000);
    vreme.tv_usec = static_cast<long>(cekanjeMs % 1000) * 1000;
    if (select(0, &zaCitanje, &zaPisanje, NULL, &vreme) == SOCKET_ERROR) {
        Isprazni();
        Sleep(cekanjeMs);
    }
}

bool SkupSoketa::MozeCitanje(SOCKET soket) const {
    return soket != INVALID_SOCKET && FD_ISSET(soket, &zaCitanje);
}

bool SkupSoketa::MozePisanje(SOCKET soket) const {
    return soket != INVALID_SOCKET && FD_ISSET(soket, &zaPisanje);
}

bool OdrzavajVezu(Veza* veza, const SkupSoketa& skup) {
    if (skup.MozePisanje(veza->Soket())) {
        veza->PosaljiOstatak();
    }
    return !veza->JePrekinuta() && !veza->SlanjeZastalo(NAJDUZI_ZASTOJ_MS);
}
