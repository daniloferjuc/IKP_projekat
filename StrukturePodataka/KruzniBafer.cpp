#include "KruzniBafer.h"

#include <limits.h>
#include <stdlib.h>

KruzniBafer::KruzniBafer()
    : elementi(NULL), kapacitet(0), pocetak(0), brojElemenata(0),
      zatvoren(false), napravljen(false), pristup(), imaElemenata(NULL), zatvaranje(NULL) {
}

KruzniBafer::~KruzniBafer() {
    Unisti();
}

Status KruzniBafer::Napravi(unsigned int noviKapacitet) {
    // Semafor prima najvise LONG_MAX.
    if (napravljen || noviKapacitet == 0 || noviKapacitet > LONG_MAX) {
        return Status::NeispravanParametar;
    }

    elementi = static_cast<void**>(calloc(noviKapacitet, sizeof(void*)));
    if (elementi == NULL) {
        return Status::NemaMemorije;
    }

    imaElemenata = CreateSemaphore(NULL, 0, static_cast<LONG>(noviKapacitet), NULL);
    zatvaranje = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (imaElemenata == NULL || zatvaranje == NULL) {
        if (imaElemenata != NULL) {
            CloseHandle(imaElemenata);
        }
        if (zatvaranje != NULL) {
            CloseHandle(zatvaranje);
        }
        imaElemenata = NULL;
        zatvaranje = NULL;
        free(elementi);
        elementi = NULL;
        return Status::GreskaSistema;
    }

    InitializeCriticalSection(&pristup);
    kapacitet = noviKapacitet;
    pocetak = 0;
    brojElemenata = 0;
    zatvoren = false;
    napravljen = true;
    return Status::Ok;
}

Status KruzniBafer::Dodaj(void* element) {
    if (!napravljen || element == NULL) {
        return Status::NeispravanParametar;
    }

    Status rezultat = Status::Ok;
    EnterCriticalSection(&pristup);
    if (zatvoren) {
        rezultat = Status::Zatvoreno;
    } else if (brojElemenata == kapacitet) {
        rezultat = Status::Puno;
    } else {
        // Oduzimanje umesto ostatka pri deljenju, da zbir ne bi presao opseg tipa.
        unsigned int doKraja = kapacitet - pocetak;
        unsigned int kraj = brojElemenata < doKraja ? pocetak + brojElemenata
                                                    : brojElemenata - doKraja;
        elementi[kraj] = element;
        brojElemenata++;
        ReleaseSemaphore(imaElemenata, 1, NULL);
    }
    LeaveCriticalSection(&pristup);
    return rezultat;
}

Status KruzniBafer::Uzmi(void** element, DWORD cekanjeMs) {
    if (!napravljen || element == NULL) {
        return Status::NeispravanParametar;
    }
    *element = NULL;

    // Kada su oba signalizirana, vraca se manji indeks. Semafor je zato prvi, pa se
    // posle zatvaranja najpre isprazni red.
    HANDLE cekaj[2] = { imaElemenata, zatvaranje };
    DWORD ishod = WaitForMultipleObjects(2, cekaj, FALSE, cekanjeMs);
    if (ishod == WAIT_TIMEOUT) {
        return Status::Prazno;
    }
    if (ishod == WAIT_OBJECT_0 + 1) {
        return Status::Zatvoreno;
    }
    if (ishod != WAIT_OBJECT_0) {
        return Status::GreskaSistema;
    }

    // Semafor je vec umanjen, pa za ovu nit sigurno postoji element.
    EnterCriticalSection(&pristup);
    *element = elementi[pocetak];
    elementi[pocetak] = NULL;
    pocetak = (pocetak + 1) % kapacitet;
    brojElemenata--;
    LeaveCriticalSection(&pristup);
    return Status::Ok;
}

void KruzniBafer::Zatvori() {
    if (!napravljen) {
        return;
    }
    EnterCriticalSection(&pristup);
    zatvoren = true;
    SetEvent(zatvaranje);
    LeaveCriticalSection(&pristup);
}

unsigned int KruzniBafer::BrojElemenata() {
    if (!napravljen) {
        return 0;
    }
    EnterCriticalSection(&pristup);
    unsigned int broj = brojElemenata;
    LeaveCriticalSection(&pristup);
    return broj;
}

void KruzniBafer::Unisti() {
    if (!napravljen) {
        return;
    }
    napravljen = false;
    DeleteCriticalSection(&pristup);
    CloseHandle(imaElemenata);
    CloseHandle(zatvaranje);
    imaElemenata = NULL;
    zatvaranje = NULL;
    free(elementi);
    elementi = NULL;
    kapacitet = 0;
    pocetak = 0;
    brojElemenata = 0;
}
