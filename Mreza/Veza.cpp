#include "Veza.h"

#include <stdlib.h>
#include <string.h>

#include "Poruke.h"

static const uint32_t POCETNI_ULAZNI_BAFER = 16 * 1024;
static const uint32_t POCETNI_IZLAZNI_BAFER = 16 * 1024;

// Menjaju se i citaju samo preko Interlocked funkcija, jer ih dele sve veze i niti.
static volatile LONGLONG ukupnoPoslato = 0;
static volatile LONGLONG ukupnoPrimljeno = 0;

Saobracaj UkupanSaobracaj() {
    Saobracaj saobracaj;
    saobracaj.poslato = static_cast<uint64_t>(InterlockedExchangeAdd64(&ukupnoPoslato, 0));
    saobracaj.primljeno = static_cast<uint64_t>(InterlockedExchangeAdd64(&ukupnoPrimljeno, 0));
    return saobracaj;
}

Veza::Veza()
    : soket(INVALID_SOCKET), ulaz(NULL), ulazKapacitet(0), ulazPocetak(0), ulazKraj(0),
      izlaz(NULL), izlazKapacitet(0), izlazPocetak(0), izlazKraj(0), poslednjiNapredak(0),
      prekinuta(false), slanje() {
    InitializeCriticalSection(&slanje);
}

Veza::~Veza() {
    Zatvori();
    DeleteCriticalSection(&slanje);
}

Status Veza::Preuzmi(SOCKET noviSoket) {
    if (noviSoket == INVALID_SOCKET || soket != INVALID_SOCKET) {
        return Status::NeispravanParametar;
    }

    // Bez Nagle-ovog algoritma, jer bi male poruke inace cekale potvrdu prethodnih.
    u_long neblokirajuci = 1;
    BOOL bezOdlaganja = TRUE;
    if (ioctlsocket(noviSoket, FIONBIO, &neblokirajuci) != 0
        || setsockopt(noviSoket, IPPROTO_TCP, TCP_NODELAY,
                      reinterpret_cast<const char*>(&bezOdlaganja), sizeof(bezOdlaganja)) != 0) {
        return Status::GreskaMreze;
    }

    ulaz = static_cast<uint8_t*>(malloc(POCETNI_ULAZNI_BAFER));
    if (ulaz == NULL) {
        return Status::NemaMemorije;
    }
    ulazKapacitet = POCETNI_ULAZNI_BAFER;
    ulazPocetak = 0;
    ulazKraj = 0;

    EnterCriticalSection(&slanje);
    soket = noviSoket;
    prekinuta = false;
    LeaveCriticalSection(&slanje);
    return Status::Ok;
}

bool Veza::ProcitajDuzinu(uint32_t* duzina) const {
    if (ulazKraj - ulazPocetak < VELICINA_POLJA_DUZINA) {
        return false;
    }
    uint32_t mrezna;
    memcpy(&mrezna, ulaz + ulazPocetak, sizeof(mrezna));
    *duzina = ntohl(mrezna);
    return true;
}

bool Veza::ImaCeluPoruku() const {
    uint32_t duzina = 0;
    return ProcitajDuzinu(&duzina) && duzina > 0 && duzina <= NAJVECA_DUZINA
           && ulazKraj - ulazPocetak - VELICINA_POLJA_DUZINA >= duzina;
}

Status Veza::PripremiUlazni(uint32_t potrebno) {
    // Neprocitani deo se pomera na pocetak samo kada iza njega nema dovoljno mesta.
    if (ulazKapacitet - ulazPocetak < potrebno || ulazKraj == ulazKapacitet) {
        memmove(ulaz, ulaz + ulazPocetak, ulazKraj - ulazPocetak);
        ulazKraj -= ulazPocetak;
        ulazPocetak = 0;
    }
    if (ulazKapacitet < potrebno) {
        uint8_t* novi = static_cast<uint8_t*>(realloc(ulaz, potrebno));
        if (novi == NULL) {
            return Status::NemaMemorije;
        }
        ulaz = novi;
        ulazKapacitet = potrebno;
    }
    return Status::Ok;
}

Status Veza::Primi(const uint8_t** podaci, uint32_t* duzina) {
    if (podaci == NULL || duzina == NULL) {
        return Status::NeispravanParametar;
    }
    if (soket == INVALID_SOCKET || JePrekinuta()) {
        return Status::Zatvoreno;
    }

    while (true) {
        uint32_t duzinaPoruke = 0;
        uint32_t potrebno = VELICINA_POLJA_DUZINA;
        if (ProcitajDuzinu(&duzinaPoruke)) {
            if (duzinaPoruke == 0 || duzinaPoruke > NAJVECA_DUZINA) {
                return Status::NeispravanFormat;
            }
            potrebno += duzinaPoruke;
            if (ulazKraj - ulazPocetak >= potrebno) {
                *podaci = ulaz + ulazPocetak + VELICINA_POLJA_DUZINA;
                *duzina = duzinaPoruke;
                ulazPocetak += potrebno;
                return Status::Ok;
            }
        }

        if (ulazPocetak == ulazKraj) {
            ulazPocetak = 0;
            ulazKraj = 0;
        }
        Status status = PripremiUlazni(potrebno);
        if (status != Status::Ok) {
            return status;
        }

        int primljeno = recv(soket, reinterpret_cast<char*>(ulaz + ulazKraj),
                             static_cast<int>(ulazKapacitet - ulazKraj), 0);
        if (primljeno == 0) {
            return Status::Zatvoreno;
        }
        if (primljeno == SOCKET_ERROR) {
            switch (WSAGetLastError()) {
            case WSAEWOULDBLOCK:
                return Status::Prazno;
            case WSAECONNRESET:
            case WSAECONNABORTED:
            case WSAESHUTDOWN:
                return Status::Zatvoreno;
            default:
                return Status::GreskaMreze;
            }
        }
        ulazKraj += static_cast<uint32_t>(primljeno);
        InterlockedExchangeAdd64(&ukupnoPrimljeno, primljeno);
    }
}

bool Veza::PredajSoketu(const uint8_t* podaci, uint32_t duzina, uint32_t* poslato) {
    *poslato = 0;
    while (*poslato < duzina) {
        int ishod = send(soket, reinterpret_cast<const char*>(podaci + *poslato),
                         static_cast<int>(duzina - *poslato), 0);
        if (ishod == SOCKET_ERROR) {
            return WSAGetLastError() == WSAEWOULDBLOCK;
        }
        *poslato += static_cast<uint32_t>(ishod);
        InterlockedExchangeAdd64(&ukupnoPoslato, ishod);
        poslednjiNapredak = GetTickCount64();
    }
    return true;
}

Status Veza::DodajUIzlazni(const uint8_t* podaci, uint32_t duzina) {
    uint32_t neposlato = izlazKraj - izlazPocetak;
    if (duzina > NAJVECI_IZLAZNI_BAFER - neposlato) {
        return Status::Puno;
    }

    if (izlazKapacitet - izlazKraj < duzina) {
        if (izlazPocetak > 0) {
            memmove(izlaz, izlaz + izlazPocetak, neposlato);
            izlazPocetak = 0;
            izlazKraj = neposlato;
        }
        // Posle pomeranja bar pola bafera mora biti slobodno, da se veliki sadrzaj ne bi
        // pomerao za svaku novu poruku.
        uint32_t noviKapacitet = izlazKapacitet == 0 ? POCETNI_IZLAZNI_BAFER : izlazKapacitet;
        while (noviKapacitet / 2 < neposlato + duzina) {
            noviKapacitet *= 2;
        }
        if (noviKapacitet != izlazKapacitet) {
            uint8_t* novi = static_cast<uint8_t*>(realloc(izlaz, noviKapacitet));
            if (novi == NULL) {
                return Status::NemaMemorije;
            }
            izlaz = novi;
            izlazKapacitet = noviKapacitet;
        }
    }

    if (neposlato == 0) {
        poslednjiNapredak = GetTickCount64(); // od sada se meri da li slanje stoji
    }
    memcpy(izlaz + izlazKraj, podaci, duzina);
    izlazKraj += duzina;
    return Status::Ok;
}

Status Veza::Posalji(const uint8_t* podaci, uint32_t duzina) {
    if (podaci == NULL || duzina == 0) {
        return Status::NeispravanParametar;
    }

    Status rezultat = Status::Ok;
    EnterCriticalSection(&slanje);
    if (soket == INVALID_SOCKET || prekinuta) {
        rezultat = Status::Zatvoreno;
    } else {
        // Direktno se salje samo kada nista ne ceka, inace bi se poruke preskakale.
        uint32_t poslato = 0;
        if (izlazPocetak == izlazKraj && !PredajSoketu(podaci, duzina, &poslato)) {
            rezultat = Status::GreskaMreze;
        } else if (poslato < duzina) {
            rezultat = DodajUIzlazni(podaci + poslato, duzina - poslato);
        }
        // Deo poruke je mozda vec otisao, pa veza posle neuspeha vise nije upotrebljiva.
        if (rezultat != Status::Ok) {
            PrekiniZakljucano();
        }
    }
    LeaveCriticalSection(&slanje);
    return rezultat;
}

Status Veza::PosaljiOstatak() {
    Status rezultat = Status::Ok;
    EnterCriticalSection(&slanje);
    if (soket == INVALID_SOCKET || prekinuta) {
        rezultat = Status::Zatvoreno;
    } else if (izlazPocetak < izlazKraj) {
        uint32_t poslato = 0;
        if (!PredajSoketu(izlaz + izlazPocetak, izlazKraj - izlazPocetak, &poslato)) {
            PrekiniZakljucano();
            rezultat = Status::GreskaMreze;
        } else {
            izlazPocetak += poslato;
            if (izlazPocetak == izlazKraj) {
                izlazPocetak = 0;
                izlazKraj = 0;
                // Bafer koji je narastao zbog spore veze se ne zadrzava.
                if (izlazKapacitet > POCETNI_IZLAZNI_BAFER) {
                    free(izlaz);
                    izlaz = NULL;
                    izlazKapacitet = 0;
                }
            }
        }
    }
    LeaveCriticalSection(&slanje);
    return rezultat;
}

bool Veza::CekaSlanje() {
    EnterCriticalSection(&slanje);
    bool ceka = !prekinuta && izlazPocetak < izlazKraj;
    LeaveCriticalSection(&slanje);
    return ceka;
}

bool Veza::SlanjeZastalo(DWORD granicaMs) {
    EnterCriticalSection(&slanje);
    bool zastalo = !prekinuta && izlazPocetak < izlazKraj
                   && GetTickCount64() - poslednjiNapredak >= granicaMs;
    LeaveCriticalSection(&slanje);
    return zastalo;
}

void Veza::PrekiniZakljucano() {
    if (soket != INVALID_SOCKET && !prekinuta) {
        prekinuta = true;
        shutdown(soket, SD_BOTH);
    }
}

void Veza::Prekini() {
    EnterCriticalSection(&slanje);
    PrekiniZakljucano();
    LeaveCriticalSection(&slanje);
}

bool Veza::JePrekinuta() {
    EnterCriticalSection(&slanje);
    bool jeste = prekinuta;
    LeaveCriticalSection(&slanje);
    return jeste;
}

void Veza::Zatvori() {
    EnterCriticalSection(&slanje);
    if (soket != INVALID_SOCKET) {
        closesocket(soket);
        soket = INVALID_SOCKET;
    }
    free(izlaz);
    izlaz = NULL;
    izlazKapacitet = 0;
    izlazPocetak = 0;
    izlazKraj = 0;
    LeaveCriticalSection(&slanje);

    free(ulaz);
    ulaz = NULL;
    ulazKapacitet = 0;
    ulazPocetak = 0;
    ulazKraj = 0;
}

SOCKET Veza::Soket() const {
    return soket;
}
