#ifndef SECUENCIA_HPP
#define SECUENCIA_HPP

#include <vector>
#include <cstdlib>

class Secuencia {
private:
    std::vector<int> pasos;

public:
    Secuencia();
    
    // Vacía la secuencia para empezar una nueva partida
    void reset();
    
    // Devuelve la longitud actual de la secuencia (el nivel actual)
    int getNumPasos() const;
    
    // Añade un nuevo color aleatorio a la secuencia
    void nuevoPaso();
    
    // Comprueba si el color introducido en un paso específico es correcto
    bool esCorrectoElPaso(int orden, int color_introducido) const;
    
    // Devuelve el color en un índice específico
    int getColorEnPaso(int orden) const;
};

#endif
