#include "Secuencia.hpp"
#include <ctime>

Secuencia::Secuencia() {
    srand(time(NULL));
    reset();
}

void Secuencia::reset() {
    pasos.clear();
}

int Secuencia::getNumPasos() const {
    return pasos.size();
}

void Secuencia::nuevoPaso() {
    // Colores: 0=Red, 1=Green, 2=Blue, 3=Yellow
    int colorAleatorio = rand() % 4;
    pasos.push_back(colorAleatorio);
}

bool Secuencia::esCorrectoElPaso(int orden, int color_introducido) const {
    if (orden < 0 || orden >= (int)pasos.size()) {
        return false;
    }
    return pasos[orden] == color_introducido;
}

int Secuencia::getColorEnPaso(int orden) const {
    if (orden < 0 || orden >= (int)pasos.size()) {
        return -1;
    }
    return pasos[orden];
}
