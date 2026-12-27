#include "Status.h"

const char* StatusTekst(Status status) {
    switch (status) {
    case Status::Ok:                  return "Ok";
    case Status::NeispravanParametar: return "Neispravan parametar";
    case Status::NemaMemorije:        return "Nema memorije";
    case Status::Prazno:              return "Prazno";
    case Status::Puno:                return "Puno";
    case Status::Zatvoreno:           return "Zatvoreno";
    case Status::NijePronadjeno:      return "Nije pronadjeno";
    case Status::VecPostoji:          return "Vec postoji";
    case Status::NeispravnaStruktura: return "Neispravna struktura";
    case Status::NeispravanFormat:    return "Neispravan format";
    case Status::GreskaSistema:       return "Greska sistema";
    case Status::GreskaMreze:         return "Greska mreze";
    }
    return "Nepoznat status";
}
