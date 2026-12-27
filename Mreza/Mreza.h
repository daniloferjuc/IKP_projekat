#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>

#include <stdint.h>

#include "Status.h"

/*
 * Pokrece WinSock 2.2. Poziva se jednom, pre bilo kog rada sa soketima.
 * Vraca Status::Ok ili Status::GreskaMreze.
 */
Status MrezaPokreni();

/*
 * Zavrsava rad sa WinSock-om. Poziva se jednom, posle uspesnog MrezaPokreni
 * i tek kada su svi soketi zatvoreni.
 */
void MrezaUgasi();

/*
 * Pravi neblokirajuci soket koji osluskuje na zadatoj adresi.
 * adresa  - IPv4 adresa u obliku teksta, npr. "127.0.0.1"
 * port    - port u redosledu bajtova racunara; 0 znaci da ga bira sistem
 * soket   - ovde se upisuje napravljen soket, zatvara ga pozivalac preko closesocket
 * Vraca Ok, NeispravanParametar ili GreskaMreze.
 */
Status NapraviOsluskivac(const char* adresa, uint16_t port, SOCKET* soket);

/*
 * Prihvata jednu vezu koja ceka na soketu za osluskivanje. Nikad ne ceka.
 * novaVeza  - ovde se upisuje soket nove veze, zatvara ga pozivalac
 * Vraca Ok, Prazno (niko ne ceka), NeispravanParametar ili GreskaMreze.
 */
Status PrihvatiVezu(SOCKET osluskivac, SOCKET* novaVeza);

/*
 * Povezuje se na zadatu adresu i ceka najduze cekanjeMs milisekundi.
 * adresa, port  - isto kao kod NapraviOsluskivac, osim sto port ne sme biti 0
 * soket         - ovde se upisuje povezan neblokirajuci soket, zatvara ga pozivalac
 * Vraca Ok, NeispravanParametar ili GreskaMreze (odbijeno ili isteklo vreme).
 */
Status PoveziSe(const char* adresa, uint16_t port, DWORD cekanjeMs, SOCKET* soket);
