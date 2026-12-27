#include "TestOkvir.h"

#include <stdio.h>
#include <stdlib.h>

static int brojTestova = 0;
static int brojPalihTestova = 0;
static int brojGresakaUTestu = 0;

void PokreniTest(const char* naziv, TestFunkcija test) {
    brojGresakaUTestu = 0;
    test();

    brojTestova++;
    if (brojGresakaUTestu == 0) {
        printf("[PROSAO] %s\n", naziv);
    } else {
        brojPalihTestova++;
        printf("[PAO]    %s (neispunjenih provera: %d)\n", naziv, brojGresakaUTestu);
    }
}

void ZabeleziProveru(bool uspeh, const char* uslov, const char* fajl, int linija) {
    if (!uspeh) {
        brojGresakaUTestu++;
        printf("  Nije ispunjeno: %s (%s:%d)\n", uslov, fajl, linija);
    }
}

void ZahtevajUslov(bool uspeh, const char* uslov, const char* fajl, int linija) {
    if (!uspeh) {
        printf("  Prekid testiranja, nije ispunjeno: %s (%s:%d)\n", uslov, fajl, linija);
        exit(1);
    }
}

int IspisiRezultat() {
    printf("\nProslo testova: %d od %d\n", brojTestova - brojPalihTestova, brojTestova);
    return brojPalihTestova;
}
