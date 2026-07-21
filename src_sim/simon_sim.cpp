#include <iostream>
#include <vector>
#include <pthread.h>
#include <unistd.h>
#include <termios.h>
#include <queue>

#include "../StateMonitor.hpp"
#include "../hw_final/Secuencia.cpp" // Incluimos directamente para compilar fácil

using namespace std;

// Estados
#define ESTADO_INICIO 0
#define ESTADO_MOSTRAR 1
#define ESTADO_INTRODUCIR 2
#define ESTADO_GAME_OVER 3
#define ESTADO_QUIT 99

StateMonitor monitor;
Secuencia secuencia_juego;

// Variables Globales de dificultad
int indice_jugador = 0;
bool juego_pausado = false;
unsigned int velocidad_secuencia_us = 500000;
unsigned int tiempo_usuario_ms = 3000;

// Sincronización
pthread_mutex_t mutex_entrada = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond_entrada = PTHREAD_COND_INITIALIZER;
std::queue<int> cola_entrada;

pthread_mutex_t mutex_pausa = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond_pausa = PTHREAD_COND_INITIALIZER;

// Nombres de colores para output
const char* nombres_colores[] = {"ROJO", "VERDE", "AZUL", "AMARILLO"};

// Terminal I/O no bloqueante
char getch() {
    char buf = 0;
    struct termios old = {0};
    if (tcgetattr(0, &old) < 0) perror("tcsetattr()");
    old.c_lflag &= ~ICANON;
    old.c_lflag &= ~ECHO;
    old.c_cc[VMIN] = 1;
    old.c_cc[VTIME] = 0;
    if (tcsetattr(0, TCSANOW, &old) < 0) perror("tcsetattr ICANON");
    if (read(0, &buf, 1) < 0) perror("read()");
    old.c_lflag |= ICANON;
    old.c_lflag |= ECHO;
    if (tcsetattr(0, TCSADRAIN, &old) < 0) perror("tcsetattr ~ICANON");
    return buf;
}

void checkPause() {
    pthread_mutex_lock(&mutex_pausa);
    while (juego_pausado) {
        pthread_cond_wait(&cond_pausa, &mutex_pausa);
    }
    pthread_mutex_unlock(&mutex_pausa);
}

void* hilo_reproductor(void* arg) {
    threadConf cfg;
    cfg.addState(ESTADO_MOSTRAR);

    for (;;) {
        monitor.waitState(&cfg);
        if (monitor.getState() == ESTADO_QUIT) break;

        cout << "\n--- NIVEL " << secuencia_juego.getNumPasos() + 1 << " ---" << endl;
        
        checkPause();
        secuencia_juego.nuevoPaso();

        for (int i = 0; i < secuencia_juego.getNumPasos(); i++) {
            checkPause();
            if (monitor.getState() != ESTADO_MOSTRAR) break;

            int color = secuencia_juego.getColorEnPaso(i);
            int freq = 440 + color * 100; 

            cout << "[LED " << nombres_colores[color] << " ON] (Sonido: " << freq << "Hz)" << endl;
            usleep(velocidad_secuencia_us);
            cout << "[LED " << nombres_colores[color] << " OFF]" << endl;
            usleep(velocidad_secuencia_us / 2);
        }

        if (monitor.getState() == ESTADO_MOSTRAR) {
            cout << "¡TU TURNO! (Tiempo max: " << tiempo_usuario_ms/1000.0 << "s)" << endl;
            monitor.changeState(ESTADO_INTRODUCIR);
        }
    }
    return NULL;
}
// ============================================================================
// HILO EVALUADOR (hilo_lector)
// ============================================================================
/**
 * @brief Hilo de evaluación del turno del jugador.
 * * Gestiona la captura asíncrona de pulsaciones desde la cola protegida (`cola_entrada`).
 * Utiliza `pthread_cond_timedwait` para implementar un temporizador de entrada con
 * tiempo absoluto (CLOCK_REALTIME).
 * * @note Estrategia de sincronización:
 * 1. Si `cola_entrada` está vacía, el hilo se bloquea hasta que:
 * a) Un callback de GPIO/teclado hace `pthread_cond_signal` tras presionar un botón.
 * b) Se alcanza el tiempo límite estricto (`timeout`), devolviendo `ETIMEDOUT`.
 * 2. Si el juego se pausa, el temporizador absoluto se reevalúa al despausar para evitar
 * que el usuario pierda tiempo mientras el juego estuvo pausado (Blind Corner Bug).
 */
void* hilo_lector(void* arg) {
    threadConf cfg;
    cfg.addState(ESTADO_INTRODUCIR);

    for (;;) {
        monitor.waitState(&cfg);
        if (monitor.getState() == ESTADO_QUIT) break;
        indice_jugador = 0;

        // BUG FIX: Clear any leftover inputs from accidental double-taps in the previous level
        pthread_mutex_lock(&mutex_entrada);
        while (!cola_entrada.empty()) cola_entrada.pop();
        pthread_mutex_unlock(&mutex_entrada);

        while (indice_jugador < secuencia_juego.getNumPasos()) {
            checkPause();

            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_sec += tiempo_usuario_ms / 1000;
            ts.tv_nsec += (tiempo_usuario_ms % 1000) * 1000000;
            if(ts.tv_nsec >= 1000000000) {
                ts.tv_sec++;
                ts.tv_nsec -= 1000000000;
            }

            pthread_mutex_lock(&mutex_entrada);
            int rc = 0;
            while (cola_entrada.empty() && monitor.getState() == ESTADO_INTRODUCIR) {
                rc = pthread_cond_timedwait(&cond_entrada, &mutex_entrada, &ts);
                
                if (juego_pausado) {
                    pthread_mutex_unlock(&mutex_entrada);
                    checkPause(); // Blocks until unpaused
                    
                    // Recalculate fresh timeout after unpausing
                    clock_gettime(CLOCK_REALTIME, &ts);
                    ts.tv_sec += tiempo_usuario_ms / 1000;
                    ts.tv_nsec += (tiempo_usuario_ms % 1000) * 1000000;
                    if(ts.tv_nsec >= 1000000000) {
                        ts.tv_sec++;
                        ts.tv_nsec -= 1000000000;
                    }
                    pthread_mutex_lock(&mutex_entrada);
                    rc = 0;
                    continue;
                }
                
                if (rc != 0) break;
            }
            
            if (monitor.getState() != ESTADO_INTRODUCIR) {
                pthread_mutex_unlock(&mutex_entrada);
                break;
            }

            if (rc != 0) {
                pthread_mutex_unlock(&mutex_entrada);
                cout << "¡TIMEOUT! Te quedaste sin tiempo." << endl;
                monitor.changeState(ESTADO_GAME_OVER);
                break;
            }

            int entrada = cola_entrada.front();
            cola_entrada.pop();
            pthread_mutex_unlock(&mutex_entrada);

            cout << "[PULSADO: " << nombres_colores[entrada] << "]" << endl;

            if (secuencia_juego.esCorrectoElPaso(indice_jugador, entrada)) {
                indice_jugador++;
                if (indice_jugador == secuencia_juego.getNumPasos()) {
                    cout << ">> Secuencia Correcta" << endl;
                    usleep(500000);
                    monitor.changeState(ESTADO_MOSTRAR);
                }
            } else {
                cout << ">> Secuencia INCORRECTA" << endl;
                monitor.changeState(ESTADO_GAME_OVER);
                break;
            }
        }
    }
    return NULL;
}

void* hilo_animacion(void* arg) {
    threadConf cfg;
    cfg.addState(ESTADO_GAME_OVER);

    for (;;) {
        monitor.waitState(&cfg);
        if (monitor.getState() == ESTADO_QUIT) break;

        cout << "\n###########################" << endl;
        cout << "#       GAME OVER         #" << endl;
        cout << "###########################" << endl;
        cout << "Has fallado en el nivel: " << secuencia_juego.getNumPasos() << endl;
        
        cout << "[SONIDO FALLO]" << endl;
        usleep(1000000);

        secuencia_juego.reset();
        
        pthread_mutex_lock(&mutex_entrada);
        while(!cola_entrada.empty()) cola_entrada.pop();
        pthread_mutex_unlock(&mutex_entrada);

        cout << "Pulsa 's' para volver a jugar." << endl;
        monitor.changeState(ESTADO_INICIO);
    }
    return NULL;
}

// Hilo que simula las entradas de hardware (teclado)
void* hilo_hardware_input(void* arg) {
    for (;;) {
        char c = getch();
        if (c == 'q' || c == 'Q') {
            cout << "Saliendo del simulador..." << endl;
            monitor.changeState(ESTADO_QUIT);
            break;
        }

        if (c == 'p' || c == 'P') {
            pthread_mutex_lock(&mutex_pausa);
            juego_pausado = !juego_pausado;
            if (!juego_pausado) {
                pthread_cond_broadcast(&cond_pausa);
                cout << "[PAUSA DESACTIVADA]" << endl;
            } else {
                cout << "[PAUSA ACTIVADA]" << endl;
            }
            pthread_mutex_unlock(&mutex_pausa);
            continue;
        }

        if (c == 's' || c == 'S') {
            if (monitor.getState() == ESTADO_INICIO) {
                cout << "[START BUTTON] INICIANDO..." << endl;
                monitor.changeState(ESTADO_MOSTRAR);
            }
            continue;
        }

        // Control de botones de juego
        int color = -1;
        if (c == 'r') color = 0;
        else if (c == 'g') color = 1;
        else if (c == 'b') color = 2;
        else if (c == 'y') color = 3;

        if (color != -1 && monitor.getState() == ESTADO_INTRODUCIR && !juego_pausado) {
            pthread_mutex_lock(&mutex_entrada);
            cola_entrada.push(color);
            pthread_cond_signal(&cond_entrada);
            pthread_mutex_unlock(&mutex_entrada);
        }
    }
    return NULL;
}

int main() {
    cout << "=== SIMULADOR DE HARDWARE SIMON ===" << endl;
    cout << "Controles:" << endl;
    cout << " 's' -> Boton Inicio (Start)" << endl;
    cout << " 'p' -> Boton Pausa" << endl;
    cout << " 'r' -> Rojo, 'g' -> Verde, 'b' -> Azul, 'y' -> Amarillo" << endl;
    cout << " 'q' -> Salir del simulador" << endl;

    pthread_t t_reproductor, t_lector, t_animacion, t_input;
    pthread_create(&t_reproductor, NULL, hilo_reproductor, NULL);
    pthread_create(&t_lector, NULL, hilo_lector, NULL);
    pthread_create(&t_animacion, NULL, hilo_animacion, NULL);
    pthread_create(&t_input, NULL, hilo_hardware_input, NULL);

    monitor.changeState(ESTADO_INICIO);

    // Esperar a que el hilo de input termine (tecla q)
    pthread_join(t_input, NULL);

    // Despertar hilos bloqueados para que mueran
    pthread_mutex_lock(&mutex_pausa);
    juego_pausado = false;
    pthread_cond_broadcast(&cond_pausa);
    pthread_mutex_unlock(&mutex_pausa);
    
    pthread_mutex_lock(&mutex_entrada);
    pthread_cond_broadcast(&cond_entrada);
    pthread_mutex_unlock(&mutex_entrada);

    return 0;
}
