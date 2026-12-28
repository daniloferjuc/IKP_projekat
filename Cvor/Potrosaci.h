#pragma once

#include <windows.h>
#include <stdint.h>

#include "Konfiguracija.h"
#include "Posiljalac.h"
#include "Status.h"

/* Odgovor usporenog potrosaca, koji Tajmer nit salje kada mu dodje vreme. */
struct OdlozenOdgovor {
    Posiljalac posiljalac;
    uint64_t requestId;
    const CvorStabla* potrosac;
    ULONGLONG vremeSlanja;
    ULONGLONG rok;                  // posle ovoga roditelj vise ne prihvata odgovor
    OdlozenOdgovor* sledeci;
};

/* Sta potrosac radi sa zahtevom. */
enum class OdlukaPotrosaca {
    OdgovoriOdmah,
    OdgovoriKasnije,
    NeOdgovaraj
};

/*
 * Potrosaci koji rade u istom procesu, odnosno svi sa istom adresom i portom. Za testiranje
 * timeout-a svaki moze da se uspori ili iskljuci, nezavisno od ostalih.
 *
 * Podesavanja se zadaju pre pokretanja niti. Metode Primi, UzmiDospele,
 * OdbaciZakasnele i ImaOdlozenih sme da pozove bilo koja nit.
 */
class Potrosaci {
public:
    Potrosaci();

    /* Oslobadja i odgovore koji nisu poslati. */
    ~Potrosaci();

    Potrosaci(const Potrosaci&) = delete;
    Potrosaci& operator=(const Potrosaci&) = delete;

    /* Nalazi sve potrosace sa istom adresom i portom kao cvor. Vraca Ok ili NemaMemorije. */
    Status Napravi(const Konfiguracija& konfiguracija, const CvorStabla* cvor);

    /*
     * Podesava ponasanje potrosaca.
     * kasnjenjeMs  - koliko ceka pre odgovora, 0 za odgovor bez cekanja
     * iskljucen    - true ako uopste ne odgovara
     * Vraca Ok ili NijePronadjeno (potrosac nije u ovom procesu).
     */
    Status Podesi(uint32_t id, DWORD kasnjenjeMs, bool iskljucen);

    /*
     * Odlucuje sta se radi sa zahtevom. Kada odgovor treba poslati kasnije, sama ga pamti.
     * rok       - vreme do kada roditelj ceka odgovor
     * potrosac  - ovde se upisuje trazeni potrosac, ili NULL ako nije u ovom procesu
     */
    OdlukaPotrosaca Primi(uint32_t ciljniId, uint64_t requestId, const Posiljalac& posiljalac,
                          ULONGLONG rok, const CvorStabla** potrosac);

    /* Vraca listu odgovora kojima je doslo vreme. Svaki pozivalac oslobadja sa free. */
    OdlozenOdgovor* UzmiDospele(ULONGLONG sada);

    /*
     * Odbacuje odgovore koji bi bili poslati tek posle svog roka, jer ih roditelj ne bi ni
     * prihvatio. Poziva se pri gasenju, da ono ne bi trajalo duze od najduzeg roka.
     */
    void OdbaciZakasnele();

    /* Vraca true ako bar jedan odgovor jos ceka svoje vreme. */
    bool ImaOdlozenih();

private:
    struct Potrosac {
        const CvorStabla* cvor;
        DWORD kasnjenjeMs;
        bool iskljucen;
        // Kasnjenje jednog potrosaca je stalno, pa je red vec sortiran po vremenu slanja.
        OdlozenOdgovor* prvi;
        OdlozenOdgovor* poslednji;
    };

    /* Vraca potrosaca sa zadatim ID-jem, ili NULL. */
    Potrosac* Nadji(uint32_t id);

    /* Dodaje odgovor na kraj reda potrosaca. Kriticna sekcija mora biti zauzeta. */
    static void DodajNaKraj(Potrosac* potrosac, OdlozenOdgovor* odgovor);

    Potrosac* potrosaci;            // sortirani po ID-ju
    unsigned int brojPotrosaca;
    CRITICAL_SECTION pristup;       // stiti redove odlozenih odgovora
};
