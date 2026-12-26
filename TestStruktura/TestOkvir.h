#pragma once

/* Funkcija koja izvrsava jedan test. */
typedef void (*TestFunkcija)();

/*
 * Izvrsava jedan test i ispisuje da li je prosao.
 * naziv  - naziv testa za ispis
 * test   - funkcija testa, u kojoj se koristi makro PROVERI
 */
void PokreniTest(const char* naziv, TestFunkcija test);

/*
 * Belezi rezultat jedne provere. Poziva se preko makroa PROVERI.
 * uspeh  - da li je uslov ispunjen
 * uslov  - tekst uslova
 * fajl, linija - mesto provere u kodu
 */
void ZabeleziProveru(bool uspeh, const char* uslov, const char* fajl, int linija);

/*
 * Ispisuje ukupan rezultat svih pokrenutih testova.
 * Vraca broj testova koji nisu prosli.
 */
int IspisiRezultat();

/* Proverava uslov i nastavlja test i kada uslov nije ispunjen. */
#define PROVERI(uslov) ZabeleziProveru((uslov), #uslov, __FILE__, __LINE__)
