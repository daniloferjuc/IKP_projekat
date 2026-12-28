#pragma once

#include <winsock2.h>
#include <stdint.h>

#include "HashMapa.h"
#include "Konfiguracija.h"
#include "Poruke.h"
#include "Status.h"
#include "Veza.h"

/* Rezultati svih zahteva poslatih preko jednog klijenta. */
struct StatistikaKlijenta {
    unsigned int poslato;
    unsigned int potpunih;
    unsigned int delimicnih;
    unsigned int nepoznatCilj;
    unsigned int pogresanZbir;      // zbir se ne slaze sa konfiguracijom i neodgovorenima
    unsigned int neocekivanih;      // ponovljen odgovor ili odgovor na nepostojeci zahtev
    double najkraceMs;
    double najduzeMs;
    double ukupnoMs;                // zbir trajanja svih zahteva, za racunanje proseka
};

/*
 * Klijent koji preko jedne stalne veze salje zahteve korenu.
 *
 * Zahteve salje nit koja poziva Posalji, a odgovore prima posebna nit. Tako se odgovori citaju
 * i dok se zahtevi jos salju, pa se baferi ne pune na obe strane. Broj zahteva koji cekaju
 * odgovor ogranicava semafor.
 */
class Klijent {
public:
    Klijent();

    /* Poziva Zatvori. */
    ~Klijent();

    Klijent(const Klijent&) = delete;
    Klijent& operator=(const Klijent&) = delete;

    /*
     * Povezuje se sa korenom i pokrece nit koja prima odgovore.
     * konfiguracija      - ista kao kod cvorova, mora da postoji dok postoji i ovaj objekat
     * najviseUToku       - najveci broj zahteva koji istovremeno cekaju odgovor
     * ispisujOdgovore    - true ako svaki odgovor treba ispisati po delovima
     * Vraca Ok, NeispravanParametar, NemaMemorije, GreskaSistema ili GreskaMreze.
     */
    Status Povezi(const Konfiguracija& konfiguracija, unsigned int najviseUToku,
                  bool ispisujOdgovore);

    /*
     * Salje zahtev za jedan deo. Ako je u toku najvise dozvoljenih zahteva, prvo ceka da
     * stigne neki odgovor.
     * Vraca Ok, NemaMemorije, Zatvoreno (veza je prekinuta) ili Prazno (koren ne odgovara).
     */
    Status Posalji(uint32_t ciljniId);

    /*
     * Ceka odgovore na sve poslate zahteve.
     * Vraca Ok, Zatvoreno (veza je prekinuta) ili Prazno (koren ne odgovara).
     */
    Status SacekajSve();

    /* Zavrsava nit i zatvara vezu. Sme da se pozove vise puta. */
    void Zatvori();

    /* Vraca rezultate. Poziva se posle metode SacekajSve ili Zatvori. */
    const StatistikaKlijenta& Statistika() const;

private:
    struct ZahtevUToku {
        uint32_t ciljniId;
        LONGLONG vremeSlanja;       // QueryPerformanceCounter
    };

    static DWORD WINAPI NitOdgovori(LPVOID parametar);
    static Obilazak OslobodiZahtev(uint64_t kljuc, void* vrednost, void* kontekst);

    void PrimajOdgovore();
    /* Cita sve prispele odgovore. Vraca false ako vezu treba zatvoriti. */
    bool ProcitajPrispele();
    void ObradiOdgovor(const Odgovor& odgovor);

    /*
     * Ceka jedno mesto na semaforu, ali ne duze od najveceg budzeta korena sa rezervom.
     * Vraca isto sto i SacekajSve.
     */
    Status ZauzmiMesto();

    const Konfiguracija* konfiguracija;
    Veza veza;
    HashMapa uToku;                 // requestId -> ZahtevUToku*
    StatistikaKlijenta statistika;  // dok nit radi, menja je samo ona, osim polja poslato
    uint64_t poslednjiId;
    unsigned int najviseUToku;
    bool ispisuj;
    LONGLONG otkucajaUSekundi;

    HANDLE slobodnaMesta;           // semafor
    HANDLE vezaPrekinuta;           // dogadjaj
    HANDLE kraj;                    // dogadjaj
    HANDLE nit;
};
