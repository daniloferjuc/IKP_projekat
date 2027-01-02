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
    unsigned int pogresanZbir;      // ukupan zbir ili zbir nekog dela se ne slaze sa konfiguracijom
    unsigned int pogresanSpisak;    // spisak neodgovorenih nije onakav kakav se ocekuje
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
     * Priprema pamcenje trajanja svakog zahteva, za metodu Percentil. Poziva se pre Povezi.
     * brojZahteva  - koliko ce najvise zahteva biti poslato; trajanja preko toga se ne pamte
     * Vraca Ok, NeispravanParametar ili NemaMemorije.
     */
    Status PripremiMerenje(unsigned int brojZahteva);

    /*
     * Zadaje da potrosaci sa ID-jem od najmanjiId do najveciId ne odgovaraju, a da svi ostali
     * odgovaraju. Tada se za svaki odgovor proverava i spisak neodgovorenih. Poziva se pre
     * Povezi. Bez ovoga se spisak ne proverava.
     */
    void OcekujNeodgovorene(uint32_t najmanjiId, uint32_t najveciId);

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

    /*
     * Vraca trajanje u milisekundama od kog nije duze zadati procenat zahteva, na primer 95.
     * Poziva se posle metode Zatvori. Vraca 0 ako nijedno trajanje nije zapamceno.
     */
    double Percentil(unsigned int procenat);

private:
    struct ZahtevUToku {
        uint32_t ciljniId;
        LONGLONG vremeSlanja;       // QueryPerformanceCounter
    };

    /* Pocetna funkcija niti koja prima odgovore. Parametar je Klijent*. */
    static DWORD WINAPI NitOdgovori(LPVOID parametar);
    /* Za HashMapa::Obidji: oslobadja zapis zahteva na koji nije stigao odgovor. */
    static Obilazak OslobodiZahtev(uint64_t kljuc, void* vrednost, void* kontekst);

    /* Prima odgovore do dogadjaja kraj ili prekida veze. */
    void PrimajOdgovore();
    /* Cita sve prispele odgovore. Vraca false ako vezu treba zatvoriti. */
    bool ProcitajPrispele();
    /* Meri trajanje, proverava zbirove i spisak i oslobadja mesto za sledeci zahtev. */
    void ObradiOdgovor(const Odgovor& odgovor);
    /* Uporedjuje spisak neodgovorenih sa onim koji je zadat metodom OcekujNeodgovorene. */
    bool IspravanSpisak(const CvorStabla* cilj, const Odgovor& odgovor) const;

    /*
     * Ceka jedno mesto na semaforu, ali ne duze od najveceg budzeta korena sa rezervom.
     * Vraca isto sto i SacekajSve.
     */
    Status ZauzmiMesto();

    const Konfiguracija* konfiguracija;
    Veza veza;
    HashMapa uToku;                 // requestId -> ZahtevUToku*
    StatistikaKlijenta statistika;  // dok nit radi, menja je samo ona, osim polja poslato
    double* trajanja;               // u ms, redom kojim stizu odgovori; NULL ako se ne pamte
    unsigned int brojTrajanja;
    unsigned int kapacitetTrajanja;
    bool proveriSpisak;
    uint32_t prviNeodgovoren;
    uint32_t poslednjiNeodgovoren;
    uint64_t poslednjiId;
    unsigned int najviseUToku;
    bool ispisuj;
    LONGLONG otkucajaUSekundi;

    HANDLE slobodnaMesta;           // semafor
    HANDLE vezaPrekinuta;           // dogadjaj
    HANDLE kraj;                    // dogadjaj
    HANDLE nit;
};
