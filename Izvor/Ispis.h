#pragma once

#include "Poruke.h"
#include "Stablo.h"

/* Ispisuje sve cvorove iz konfiguracije sa njihovim ID-jevima. */
void IspisiTopologiju(const Stablo& stablo);

/*
 * Ispisuje rezultat zahteva po delovima i spisak potrosaca koji nisu odgovorili.
 * cilj        - trazeni deo, ili NULL ako ne postoji
 * trajanjeMs  - vreme od slanja zahteva do prijema odgovora
 */
void IspisiOdgovor(const Stablo& stablo, const CvorStabla* cilj, const Odgovor& odgovor,
                   double trajanjeMs);
