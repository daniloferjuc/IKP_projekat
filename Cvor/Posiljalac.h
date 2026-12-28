#pragma once

#include <stdint.h>

/* Oznaka veze sa koje je zahtev stigao. Vazi i kada se ta veza u medjuvremenu zatvori. */
struct Posiljalac {
    unsigned int mesto;         // redni broj u nizu ulaznih veza
    uint32_t generacija;        // menja se svaki put kada se veza na tom mestu zatvori
};
