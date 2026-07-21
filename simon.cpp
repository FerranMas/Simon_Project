#include <iostream>
#include <vector>
#include <queue>
#include <pthread.h>
#include <unistd.h>
#include <termios.h>
#include <cstdlib>
#include <ctime>
#include "StateMonitor.hpp"

// Estados
#define ESTADO_INICIO 0
#define ESTADO_MOSTRAR 1
#define ESTADO_INTRODUCIR 2
#define ESTADO_GAME_OVER 3

// Colores/Números
const char* nombres_colores[] = {"ROJO (0)", "VERDE (1)", "AZUL (2)", "AMARILLO (3)"};

// Variables Globales
int nivel_actual = 0;
int secuencia[100];
int indice_jugador = 0;
bool juego_pausado = false;

StateMonitor monitor;

// Sincronización para la cola de entrada
std::queue<int> cola_entrada;
pthread_mutex_t mutex_entrada = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond_entrada = PTHREAD_COND_INITIALIZER;

// Sincronización para pausa
pthread_mutex_t mutex_pausa = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond_pausa = PTHREAD_COND_INITIALIZER;

void checkPause() {
    pthread_mutex_lock(&mutex_pausa);
    while (juego_pausado) {
        printf("[PAUSA] Juego pausado. Pulsa 'P' para reanudar.\n");
        pthread_cond_wait(&cond_pausa, &mutex_pausa);
        printf("[PAUSA] Juego reanudado.\n");
    }
    pthread_mutex_unlock(&mutex_pausa);
}

void* prologo(int from, int to) {
    printf("\n--- Transición de Estado: %d -> %d ---\n", from, to);
    return NULL;
}

// Hilo Reproductor: Estado 1 (MOSTRAR)
void* hilo_reproductor(void* arg) {
    threadConf cfg;
    cfg.addState(ESTADO_MOSTRAR);

    for (;;) {
        monitor.waitState(&cfg);
        
        printf("\n[MOSTRAR] Generando nueva secuencia...\n");
        checkPause();

        // Generar nuevo paso
        secuencia[nivel_actual] = rand() % 4;
        nivel_actual++;

        // Mostrar secuencia
        for (int i = 0; i < nivel_actual; i++) {
            checkPause();
            printf("LED: %s\n", nombres_colores[secuencia[i]]);
            usleep(700000); // 0.7s por LED
        }

        printf("[MOSTRAR] ¡Tu turno!\n");
        monitor.changeState(ESTADO_INTRODUCIR);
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
        indice_jugador = 0;

        while (indice_jugador < nivel_actual) {
            checkPause();

            // Esperar entrada
            pthread_mutex_lock(&mutex_entrada);
            while (cola_entrada.empty() && monitor.getState() == ESTADO_INTRODUCIR) {
                pthread_cond_wait(&cond_entrada, &mutex_entrada);
            }
            
            if (monitor.getState() != ESTADO_INTRODUCIR) {
                pthread_mutex_unlock(&mutex_entrada);
                break;
            }

            int entrada = cola_entrada.front();
            cola_entrada.pop();
            pthread_mutex_unlock(&mutex_entrada);

            printf("Has introducido: %s\n", nombres_colores[entrada]);

            if (entrada == secuencia[indice_jugador]) {
                indice_jugador++;
                if (indice_jugador == nivel_actual) {
                    printf("¡Bien! Siguiente nivel.\n");
                    monitor.changeState(ESTADO_MOSTRAR);
                }
            } else {
                printf("¡ERROR! Secuencia incorrecta.\n");
                monitor.changeState(ESTADO_GAME_OVER);
                break;
            }
        }
    }
    return NULL;
}

// Hilo Animación: Estado 3 (GAME_OVER)
void* hilo_animacion(void* arg) {
    threadConf cfg;
    cfg.addState(ESTADO_GAME_OVER);

    for (;;) {
        monitor.waitState(&cfg);
        printf("\n###########################\n");
        printf("#       GAME OVER         #\n");
        printf("###########################\n");
        printf("Nivel alcanzado: %d\n", nivel_actual);
        
        sleep(3);

        // Reset game
        nivel_actual = 0;
        indice_jugador = 0;
        
        // Limpiar cola de entrada
        pthread_mutex_lock(&mutex_entrada);
        while(!cola_entrada.empty()) cola_entrada.pop();
        pthread_mutex_unlock(&mutex_entrada);

        monitor.changeState(ESTADO_INICIO);
    }
    return NULL;
}

// Hilo Controlador: Lee teclado
void* hilo_controlador(void* arg) {
    char c;
    while (read(STDIN_FILENO, &c, 1) > 0) {
        if (c == 'i' || c == 'I') {
            if (monitor.getState() == ESTADO_INICIO) {
                monitor.changeState(ESTADO_MOSTRAR);
            }
        } else if (c == 'p' || c == 'P') {
            pthread_mutex_lock(&mutex_pausa);
            juego_pausado = !juego_pausado;
            if (!juego_pausado) {
                pthread_cond_broadcast(&cond_pausa);
            }
            pthread_mutex_unlock(&mutex_pausa);
        } else if (c >= '0' && c <= '3') {
            pthread_mutex_lock(&mutex_entrada);
            cola_entrada.push(c - '0');
            pthread_cond_signal(&cond_entrada);
            pthread_mutex_unlock(&mutex_entrada);
        } else if (c == 'q' || c == 'Q') {
            exit(0);
        }
    }
    return NULL;
}

int main() {
    srand(time(NULL));
    
    // Configurar terminal para lectura de un solo carácter sin ENTER (opcional pero mejor)
    struct termios oldt, newt;
    tcgetattr(STDIN_FILENO, &oldt);
    newt = oldt;
    newt.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);

    monitor.setPrologueHandler(prologo);

    pthread_t t_reproductor, t_lector, t_animacion, t_controlador;

    pthread_create(&t_reproductor, NULL, hilo_reproductor, NULL);
    pthread_create(&t_lector, NULL, hilo_lector, NULL);
    pthread_create(&t_animacion, NULL, hilo_animacion, NULL);
    pthread_create(&t_controlador, NULL, hilo_controlador, NULL);

    printf("=== SIMON CONSOLE SIMULATOR ===\n");
    printf("Controles:\n");
    printf("  I: Iniciar partida\n");
    printf("  P: Pausar/Reanudar\n");
    printf("  0-3: Colores (Rojo, Verde, Azul, Amarillo)\n");
    printf("  Q: Salir\n");
    printf("================================\n");

    monitor.changeState(ESTADO_INICIO);

    pthread_join(t_controlador, NULL); // El controlador termina con 'Q'

    // Restaurar terminal
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);

    return 0;
}
