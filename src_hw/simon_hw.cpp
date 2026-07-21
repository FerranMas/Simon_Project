#include <iostream>
#include <vector>
#include <pthread.h>
#include <unistd.h>
#include <cmath>
#include <queue>

#include "GPIOuniv.h"
#include "ADC.h"
#include "PWMuniv.h"
#include "../StateMonitor.hpp"
#include "Secuencia.hpp"

using namespace BBB;
using namespace std;

// Estados
#define ESTADO_INICIO 0
#define ESTADO_MOSTRAR 1
#define ESTADO_INTRODUCIR 2
#define ESTADO_GAME_OVER 3

StateMonitor monitor;
Secuencia secuencia_juego;

// Variables Globales de dificultad
int indice_jugador = 0;
bool juego_pausado = false;
unsigned int velocidad_secuencia_us = 1000000;
unsigned int tiempo_usuario_ms = 3000;

// Sincronización
pthread_mutex_t mutex_entrada = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond_entrada = PTHREAD_COND_INITIALIZER;
std::queue<int> cola_entrada;

pthread_mutex_t mutex_pausa = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond_pausa = PTHREAD_COND_INITIALIZER;

// Componentes Hardware
GPIOuniv* leds[4];
GPIOuniv* btns[4];
GPIOuniv* btnStartPause;
GPIOuniv* btnReset;
GPIOuniv* ledPause;
// ============================================================================
// CONFIGURACIÓN DE PERIFÉRICOS ANALÓGICOS (ADC) Y SERVOS (PWM)
// ============================================================================
// NOTA HARDWARE: Los canales ADC de la BeagleBone Black (AIN0, AIN1) operan a un 
// máximo estricto de 1.8V. Los potenciómetros se conectan exclusivamente a VDD_ADC (1.8V)
// para evitar daños irreparables en el SoC Sitara AM335x.
ADC* adcSpeed;    // Controla la velocidad de reproducción de la secuencia
ADC* adcTimeout;  // Controla el tiempo límite de respuesta del jugador
ADC* adcSpeed;
ADC* adcTimeout;
PWM* servoSpeed;
PWM* servoTimeout;
PWM* buzzer;

void checkPause() {
    pthread_mutex_lock(&mutex_pausa);
    while (juego_pausado) {
        pthread_cond_wait(&cond_pausa, &mutex_pausa);
    }
    pthread_mutex_unlock(&mutex_pausa);
}

void playTone(int frequency, int duration_us) {
    if (frequency > 0) {
        buzzer->setPeriod((unsigned int)(1000000000 / frequency)); // ns
        buzzer->setDutyCycle((unsigned int)(500000000 / frequency)); // 50% duty
        buzzer->run();
    }
    usleep(duration_us);
    buzzer->stop();
}

void* hilo_reproductor(void* arg) {
    threadConf cfg;
    cfg.addState(ESTADO_MOSTRAR);

    for (;;) {
        monitor.waitState(&cfg);
        cout << "[MOSTRAR] Generando nivel " << secuencia_juego.getNumPasos() + 1 << endl;
        
        checkPause();
        secuencia_juego.nuevoPaso();

        for (int i = 0; i < secuencia_juego.getNumPasos(); i++) {
            checkPause();
            if (monitor.getState() != ESTADO_MOSTRAR) break; // Salida rápida por Reset
            int color = secuencia_juego.getColorEnPaso(i);
            
            // Tonos musicales muy distintos para cada botón (Do, Mi, Sol, Do alto)
            int frecuencias[] = {261, 329, 392, 523}; 
            int freq = frecuencias[color]; 

            leds[color]->setValue(GPIOuniv::HIGH);
            playTone(freq, velocidad_secuencia_us);
            leds[color]->setValue(GPIOuniv::LOW);
            
            usleep(velocidad_secuencia_us / 2);
        }

        if (monitor.getState() == ESTADO_MOSTRAR) {
            cout << "[MOSTRAR] ¡Tu turno! Tienes " << tiempo_usuario_ms/1000.0 << "s por color." << endl;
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
        indice_jugador = 0;

        // BUG FIX: Clear any leftover inputs from accidental double-taps in the previous level
        pthread_mutex_lock(&mutex_entrada);
        while (!cola_entrada.empty()) cola_entrada.pop();
        pthread_mutex_unlock(&mutex_entrada);

        while (indice_jugador < secuencia_juego.getNumPasos()) {
            checkPause();
            if (monitor.getState() != ESTADO_INTRODUCIR) break; // Salida rápida por Reset

            // Lógica del Timeout con reloj absoluto (pthread_cond_timedwait)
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
                    
                    if (monitor.getState() != ESTADO_INTRODUCIR) {
                        pthread_mutex_lock(&mutex_entrada);
                        break; // Salida por Reset
                    }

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

            if (rc != 0) { // Timeout alcanzado (ETIMEDOUT)
                pthread_mutex_unlock(&mutex_entrada);
                cout << "¡TIMEOUT! Te quedaste sin tiempo." << endl;
                monitor.changeState(ESTADO_GAME_OVER);
                break;
            }

            int entrada = cola_entrada.front();
            cola_entrada.pop();
            pthread_mutex_unlock(&mutex_entrada);

            // Iluminar y emitir sonido breve por pulsación
            int frecuencias[] = {261, 329, 392, 523};
            leds[entrada]->setValue(GPIOuniv::HIGH);
            playTone(frecuencias[entrada], 200000);
            leds[entrada]->setValue(GPIOuniv::LOW);

            if (secuencia_juego.esCorrectoElPaso(indice_jugador, entrada)) {
                indice_jugador++;
                if (indice_jugador == secuencia_juego.getNumPasos()) {
                    cout << "¡Bien! Siguiente nivel." << endl;
                    playTone(1000, 300000); // Tono acierto
                    usleep(500000);
                    monitor.changeState(ESTADO_MOSTRAR);
                }
            } else {
                cout << "¡ERROR! Secuencia incorrecta." << endl;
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
        cout << "\n###########################\n#       GAME OVER         #\n###########################\n";
        cout << "Nivel alcanzado: " << secuencia_juego.getNumPasos() << endl;
        
        // Tono muy grave (deep) para Game Over
        playTone(150, 400000); 
        playTone(100, 800000); 

        secuencia_juego.reset();
        
        pthread_mutex_lock(&mutex_entrada);
        while(!cola_entrada.empty()) cola_entrada.pop();
        pthread_mutex_unlock(&mutex_entrada);

        ledPause->setValue(GPIOuniv::HIGH);
        monitor.changeState(ESTADO_INICIO);
    }
    return NULL;
}

// Hilo para leer ADCs y actualizar Servos (Dificultad)
void* hilo_diales(void* arg) {
    for (;;) {
        int valSpeed = adcSpeed->readAnalog();
        int valTimeout = adcTimeout->readAnalog();

        // Mapear lectura (0-4095) a velocidad (2000ms a 200ms, invertido)
        velocidad_secuencia_us = 200000 + ((4095.0 - (float)valSpeed) / 4095.0) * 1800000;
        
        // Mapear lectura (0-4095) a timeout (1000ms a 5000ms)
        tiempo_usuario_ms = 1000 + ((float)valTimeout / 4095.0) * 4000;

        // Mapear a pulsos PWM Servo (Izquierda: 2400000 ns, Derecha: 1300000 ns)
        unsigned int dutySpeed = 2400000 - ((float)valSpeed / 4095.0) * (2400000 - 1300000);
        unsigned int dutyTimeout = 2400000 - ((float)valTimeout / 4095.0) * (2400000 - 1300000);
        
        servoSpeed->setDutyCycle(dutySpeed);
        servoTimeout->setDutyCycle(dutyTimeout);

        usleep(100000); // 100ms refresh rate
    }
    return NULL;
}

/**
 * @brief Callback disparado por interrupción de hardware (GPIO RISING Edge).
 * * Se ejecuta en el contexto del driver GPIO cuando un usuario presiona un botón.
 * * @param color Índice del color presionado (0:Rojo, 1:Verde, 2:Azul, 3:Amarillo).
 * @note Acondicionamiento de señal:
 * - El kernel de Linux aplica un filtro de rebotes (debouncing) de 200ms configurado
 * vía `GPIOuniv::setDebounceTime` para prevenir falsos disparos mecánicos.
 * - La pulsación se inserta en `cola_entrada` dentro de una región crítica protegida
 * por `mutex_entrada`.
 */
int handleBtnColor(int color) {
    ...
int handleBtnColor(int color) {
    if (monitor.getState() == ESTADO_INTRODUCIR && !juego_pausado) {
        pthread_mutex_lock(&mutex_entrada);
        cola_entrada.push(color);
        pthread_cond_signal(&cond_entrada);
        pthread_mutex_unlock(&mutex_entrada);
    }
    return 0;
}
int btnR(int a) { return handleBtnColor(0); }
int btnG(int a) { return handleBtnColor(1); }
int btnB(int a) { return handleBtnColor(2); }
int btnY(int a) { return handleBtnColor(3); }

int handleStartPause(int a) {
    if (monitor.getState() == ESTADO_INICIO) {
        cout << "INICIANDO JUEGO..." << endl;
        playTone(1000, 150000);
        usleep(50000); // Micro-pausa obligatoria física para poder escuchar dos pitidos en vez de uno largo
        playTone(1000, 150000);
        
        ledPause->setValue(GPIOuniv::LOW);
        monitor.changeState(ESTADO_MOSTRAR);
    } else if (monitor.getState() == ESTADO_MOSTRAR || monitor.getState() == ESTADO_INTRODUCIR) {
        pthread_mutex_lock(&mutex_pausa);
        juego_pausado = !juego_pausado;
        if (!juego_pausado) {
            pthread_cond_broadcast(&cond_pausa);
            ledPause->setValue(GPIOuniv::LOW);
            cout << "JUEGO REANUDADO" << endl;
        } else {
            ledPause->setValue(GPIOuniv::HIGH);
            cout << "JUEGO PAUSADO" << endl;
        }
        pthread_mutex_unlock(&mutex_pausa);
    }
    return 0;
}

int handleReset(int a) {
    if (monitor.getState() != ESTADO_INICIO) {
        cout << "¡RESET PULSADO! Abortando partida..." << endl;
        pthread_mutex_lock(&mutex_pausa);
        if (juego_pausado) {
            juego_pausado = false;
            pthread_cond_broadcast(&cond_pausa);
        }
        pthread_mutex_unlock(&mutex_pausa);

        pthread_mutex_lock(&mutex_entrada);
        pthread_cond_broadcast(&cond_entrada);
        pthread_mutex_unlock(&mutex_entrada);

        monitor.changeState(ESTADO_GAME_OVER);
    }
    return 0;
}

int main() {
    cout << "=== SIMON HARDWARE INICIANDO ===" << endl;

    // LEDs
    leds[0] = new GPIOuniv(GPIOuniv::P9_12);
    leds[1] = new GPIOuniv(GPIOuniv::P9_15);
    leds[2] = new GPIOuniv(GPIOuniv::P9_23);
    leds[3] = new GPIOuniv(GPIOuniv::P9_25);
    for(int i=0; i<4; i++) {
        leds[i]->setDirection(GPIOuniv::OUTPUT);
        leds[i]->setValue(GPIOuniv::LOW);
    }

    ledPause = new GPIOuniv(GPIOuniv::P9_11);
    ledPause->setDirection(GPIOuniv::OUTPUT);
    ledPause->setValue(GPIOuniv::HIGH);

    // Botones de colores
    btns[0] = new GPIOuniv(GPIOuniv::P8_11);
    btns[1] = new GPIOuniv(GPIOuniv::P8_12);
    btns[2] = new GPIOuniv(GPIOuniv::P8_14);
    btns[3] = new GPIOuniv(GPIOuniv::P8_15);
    for(int i=0; i<4; i++) {
        btns[i]->setDirection(GPIOuniv::INPUT);
        btns[i]->setActiveHigh();
        btns[i]->setEdgeType(GPIOuniv::RISING);
        btns[i]->setDebounceTime(200);
    }

    // Controles (Start/Pausa y Reset)
    btnStartPause = new GPIOuniv(GPIOuniv::P8_16);
    btnStartPause->setDirection(GPIOuniv::INPUT);
    btnStartPause->setActiveHigh();
    btnStartPause->setEdgeType(GPIOuniv::RISING);
    btnStartPause->setDebounceTime(300);

    btnReset = new GPIOuniv(GPIOuniv::P8_17);
    btnReset->setDirection(GPIOuniv::INPUT);
    btnReset->setActiveHigh();
    btnReset->setEdgeType(GPIOuniv::RISING);
    btnReset->setDebounceTime(300);

    // Dificultad y Sonido
    adcSpeed = new ADC(0);
    adcTimeout = new ADC(1);
    servoSpeed = new PWM(PWM::P9_14);
    servoTimeout = new PWM(PWM::P9_22);
    buzzer = new PWM(PWM::P8_13);

    servoSpeed->setPeriod(20000000);
    servoSpeed->run();
    servoTimeout->setPeriod(20000000);
    servoTimeout->run();
    buzzer->setPolarity(PWM::ACTIVE_HIGH);

    // Configurar interrupciones hardware
    btns[0]->waitForEdge(btnR);
    btns[1]->waitForEdge(btnG);
    btns[2]->waitForEdge(btnB);
    btns[3]->waitForEdge(btnY);
    btnStartPause->waitForEdge(handleStartPause);
    btnReset->waitForEdge(handleReset);

    // Levantar hilos
    pthread_t t_reproductor, t_lector, t_animacion, t_diales;
    pthread_create(&t_reproductor, NULL, hilo_reproductor, NULL);
    pthread_create(&t_lector, NULL, hilo_lector, NULL);
    pthread_create(&t_animacion, NULL, hilo_animacion, NULL);
    pthread_create(&t_diales, NULL, hilo_diales, NULL);

    // Beeper beeps twice at system start
    playTone(1200, 100000);
    usleep(50000);
    playTone(1200, 100000);

    monitor.changeState(ESTADO_INICIO);
    cout << "SISTEMA LISTO. CONFIGURA LOS DIALES Y PULSA INICIO." << endl;

    for (;;) { usleep(30000000); }

    return 0;
}
