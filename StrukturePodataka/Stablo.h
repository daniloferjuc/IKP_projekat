#pragma once

#include <stdint.h>

#include "Status.h"

const unsigned int DUZINA_NAZIVA = 64;
const unsigned int DUZINA_ADRESE = 64;

/* Podaci o jednom cvoru, kako su zadati u konfiguraciji. */
struct PodaciCvora {
    uint32_t id;                    // jedinstven, veci od 0
    uint32_t roditeljId;            // 0 za koren
    char naziv[DUZINA_NAZIVA];
    char adresa[DUZINA_ADRESE];
    uint16_t port;
    uint32_t potrosnja;             // u vatima za potrosaca, 0 za ostale cvorove
};

/* Cvor povezanog stabla. Pokazivaci vaze dok postoji stablo i ne oslobadjaju se posebno. */
struct CvorStabla {
    PodaciCvora podaci;
    CvorStabla* roditelj;           // NULL za koren
    CvorStabla** deca;              // sortirana po ID-ju
    unsigned int brojDece;          // 0 za potrosaca (list)
    unsigned int redniBrojDeteta;   // polozaj u nizu deca kod roditelja
    unsigned int visina;            // broj nivoa do najdubljeg lista ispod, 0 za list
    unsigned int dubina;            // broj nivoa od korena, 0 za koren
    CvorStabla** potrosaci;         // svi potrosaci u podstablu; za list je to on sam
    unsigned int brojPotrosaca;
    unsigned int brojUnutrasnjih;   // cvorovi sa decom u podstablu, zajedno sa njim samim
};

/*
 * Stablo topologije. Prvo se dodaju svi cvorovi, u bilo kom redosledu, pa se pozove Povezi.
 * Posle toga se stablo samo cita, pa ga vise niti koristi bez zakljucavanja.
 */
class Stablo {
public:
    Stablo();

    /* Poziva Unisti. */
    ~Stablo();

    Stablo(const Stablo&) = delete;
    Stablo& operator=(const Stablo&) = delete;

    /*
     * Dodaje cvor. Veze sa drugim cvorovima se proveravaju tek u metodi Povezi.
     * Vraca Ok, NeispravanParametar (ID je 0 ili je stablo vec povezano) ili NemaMemorije.
     */
    Status Dodaj(const PodaciCvora& podaci);

    /*
     * Proverava i povezuje sve dodate cvorove. Ako ne uspe, stablo ostaje nepovezano.
     * sporniId  - ako nije NULL, upisuje se ID cvora na kome je greska, ili 0
     * Vraca:
     *   Ok
     *   Prazno               - nema nijednog cvora
     *   NeispravanParametar  - stablo je vec povezano
     *   VecPostoji           - dva cvora imaju isti ID
     *   NijePronadjeno       - ne postoji roditelj cvora
     *   NeispravnaStruktura  - nema korena, ima ih vise, postoji ciklus, ili potrosnja
     *                          nije 0 kod cvora koji ima decu
     *   NemaMemorije
     */
    Status Povezi(uint32_t* sporniId);

    /* Vraca koren, ili NULL ako stablo nije povezano. */
    const CvorStabla* Koren() const;

    /* Vraca cvor sa zadatim ID-jem, ili NULL ako ne postoji ili stablo nije povezano. */
    const CvorStabla* Nadji(uint32_t id) const;

    /*
     * Rutiranje: vraca neposredno dete cvora od u cijem je podstablu trazeni cvor.
     * od        - cvor od koga zahtev krece
     * ciljniId  - ID trazenog cvora
     * Vraca NULL ako trazeni cvor ne postoji ili nije ispod cvora od.
     */
    const CvorStabla* NadjiGranu(const CvorStabla* od, uint32_t ciljniId) const;

    /*
     * Vraca cvor po rednom broju, od 0 do BrojCvorova() - 1, sortirano po ID-ju. Sluzi za
     * prolazak kroz sve cvorove. Vraca NULL ako stablo nije povezano ili je broj prevelik.
     */
    const CvorStabla* PoRedu(unsigned int redniBroj) const;

    /* Vraca broj dodatih cvorova. */
    unsigned int BrojCvorova() const;

    /* Oslobadja celo stablo. Posle toga moze da se puni iz pocetka. */
    void Unisti();

private:
    /* Isto kao Nadji, za cvorove koji su vec sortirani po ID-ju. */
    CvorStabla* NadjiSortiran(uint32_t id) const;

    /* Povezuje svaki cvor sa roditeljem i nalazi koren. */
    Status PoveziRoditelje(uint32_t* sporniId);

    /* Rasporedjuje cvorove u nizove dece njihovih roditelja. */
    void PoveziDecu();

    /*
     * Obilazi stablo od korena i racuna dubinu, visinu, potrosace i broj unutrasnjih
     * cvorova za svaki cvor.
     * Vraca broj obidjenih cvorova.
     */
    unsigned int Obidji();

    CvorStabla* cvorovi;            // posle Povezi sortirani po ID-ju
    unsigned int brojCvorova;
    unsigned int kapacitet;
    CvorStabla** svaDeca;           // nizovi dece svih cvorova, jedan za drugim
    CvorStabla** sviPotrosaci;      // potrosaci u redosledu obilaska
    CvorStabla* koren;
    bool povezano;
};
