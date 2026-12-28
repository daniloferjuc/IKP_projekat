#include "Ispis.h"

#include <inttypes.h>
#include <stdio.h>

static const int SIRINA_NAZIVA = 30;

/* Ispisuje naziv i ID, uvucene prema dubini i poravnate na istu sirinu. */
static void IspisiNaziv(const CvorStabla* cvor, unsigned int uvlacenje) {
    int uvuceno = static_cast<int>(uvlacenje * 2);
    int upisano = printf("  %*s%s (%u)", uvuceno, "", cvor->podaci.naziv, cvor->podaci.id);
    printf("%*s", upisano < SIRINA_NAZIVA ? SIRINA_NAZIVA - upisano : 1, "");
}

static void IspisiGranu(const CvorStabla* cvor, unsigned int uvlacenje) {
    IspisiNaziv(cvor, uvlacenje);
    if (cvor->brojDece == 0) {
        printf("%u W\n", cvor->podaci.potrosnja);
    } else {
        printf("deo\n");
    }
    for (unsigned int i = 0; i < cvor->brojDece; i++) {
        IspisiGranu(cvor->deca[i], uvlacenje + 1);
    }
}

void IspisiTopologiju(const Stablo& stablo) {
    IspisiGranu(stablo.Koren(), 0);
}

/* Ispisuje zbirove unutrasnjih cvorova od zadatog nanize. */
static void IspisiDelove(const CvorStabla* cvor, unsigned int uvlacenje,
                         const Odgovor& odgovor) {
    if (cvor->brojDece == 0) {
        return;
    }
    IspisiNaziv(cvor, uvlacenje);
    uint32_t i = 0;
    while (i < odgovor.brojDelova && odgovor.delovi[i].id != cvor->podaci.id) {
        i++;
    }
    if (i == odgovor.brojDelova) {
        printf("nije odgovorio\n");
        return;
    }
    printf("%" PRIu64 " W\n", odgovor.delovi[i].zbir);
    for (unsigned int j = 0; j < cvor->brojDece; j++) {
        IspisiDelove(cvor->deca[j], uvlacenje + 1, odgovor);
    }
}

void IspisiOdgovor(const Stablo& stablo, const CvorStabla* cilj, const Odgovor& odgovor,
                   double trajanjeMs) {
    if (cilj == NULL || odgovor.status == StatusOdgovora::NepoznatCilj) {
        printf("Zahtev %" PRIu64 ": trazeni deo ne postoji\n", odgovor.requestId);
        return;
    }
    printf("Zahtev %" PRIu64 ": %s, %s rezultat za %.1f ms\n", odgovor.requestId,
           cilj->podaci.naziv, odgovor.status == StatusOdgovora::Potpun ? "potpun" : "delimican",
           trajanjeMs);
    IspisiDelove(cilj, 0, odgovor);
    if (odgovor.brojNeodgovorenih > 0) {
        printf("  Nisu odgovorili:");
        for (uint32_t i = 0; i < odgovor.brojNeodgovorenih; i++) {
            const CvorStabla* potrosac = stablo.Nadji(odgovor.neodgovoreni[i]);
            printf("%s %s (%u)", i > 0 ? "," : "",
                   potrosac != NULL ? potrosac->podaci.naziv : "?", odgovor.neodgovoreni[i]);
        }
        printf("\n");
    }
    printf("  Ukupno: %" PRIu64 " W\n", odgovor.ukupanZbir);
}
