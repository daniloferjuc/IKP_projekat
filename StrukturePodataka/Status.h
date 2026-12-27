#pragma once

/* Rezultat operacije. Koriste ga sve strukture podataka i biblioteka Mreza. */
enum class Status {
    Ok,
    NeispravanParametar,
    NemaMemorije,
    Prazno,
    Puno,
    Zatvoreno,
    NijePronadjeno,
    VecPostoji,
    NeispravnaStruktura,
    NeispravanFormat,
    GreskaSistema,
    GreskaMreze
};

/*
 * Vraca citljiv naziv statusa, za ispis u konzoli i testovima.
 * status  - vrednost za koju se trazi naziv
 * Povratna vrednost je staticki tekst i ne oslobadja se.
 */
const char* StatusTekst(Status status);
