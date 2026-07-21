/*
 * StateMonitor.hpp
 * Adapted for Simon Game Console Simulator
 */

#ifndef STATEMONITOR_HPP
#define STATEMONITOR_HPP

#include <pthread.h>
#include <stdio.h>
#include <vector>
#include <algorithm>

#define MAXSTATES_DEF 10
#define MAXLISTENERS_DEF 10

class threadConf {
private:
    std::vector<int> states;
    void *arg;

public:
    threadConf() : arg(NULL) {}
    
    void addState(int s) {
        states.push_back(s);
    }
    
    bool containsState(int s) {
        return std::find(states.begin(), states.end(), s) != states.end();
    }
    
    int getNStates() { return states.size(); }
    void setArg(void *pointer) { arg = pointer; }
    void *getArg() { return arg; }
};
/**
 * @class StateMonitor
 * @brief Monitor de estados seguro para hilos (Thread-safe State Monitor).
 * * Encapsula la variable de estado interna `internalState` mediante exclusión mutua (`mutex`)
 * y variables de condición (`condition`).
 * * @details
 * - Matriz de Callbacks: `func_table[from][to][listener_idx]` almacena manejadores
 * de eventos que se disparan automáticamente cuando la FSM pasa del estado `from` al estado `to`.
 * - Sincronización: `changeState()` emite un `pthread_cond_broadcast` para despertar
 * a los hilos de trabajo bloqueados en `waitForState()`.
 */
class StateMonitor {
    ...
class StateMonitor {
private:
    static const int MAXSTATES = MAXSTATES_DEF;
    static const int MAXLISTENERS = MAXLISTENERS_DEF;
    int internalState;
    pthread_mutex_t mutex;
    pthread_cond_t condition;
    void *(*func_table[MAXSTATES][MAXSTATES][MAXLISTENERS])(int stFrom, int stTo);
    void *(*prologo_handler)(int stFrom, int stTo);

public:
    StateMonitor() {
        internalState = 0;
        mutex = PTHREAD_MUTEX_INITIALIZER;
        condition = PTHREAD_COND_INITIALIZER;

        for (int i = 0; i < MAXSTATES; i++)
            for (int j = 0; j < MAXSTATES; j++)
                for (int k = 0; k < MAXLISTENERS; k++) {
                    func_table[i][j][k] = NULL;
                }
        prologo_handler = NULL;
    }

    int waitState(threadConf *cfg) {
        int auxState;
        pthread_mutex_lock(&mutex);
        while (!cfg->containsState(internalState)) {
            pthread_cond_wait(&condition, &mutex);
        }
        auxState = internalState;
        pthread_mutex_unlock(&mutex);
        return (auxState);
    }

    int changeState(int st) {
        pthread_mutex_lock(&mutex);
        int from = internalState;
        if (prologo_handler != NULL) {
            (*prologo_handler)(from, st);
        }
        for (int i = 0; i < MAXLISTENERS; i++) {
            if (func_table[from][st][i] != NULL) {
                (*func_table[from][st][i])(from, st);
            }
        }
        internalState = st;
        pthread_cond_broadcast(&condition);
        pthread_mutex_unlock(&mutex);
        return (0);
    }

    int getState() {
        int aux;
        pthread_mutex_lock(&mutex);
        aux = internalState;
        pthread_mutex_unlock(&mutex);
        return (aux);
    }

    int addStateChangeListener(int fromState, int toState, void *(*handle)(int, int)) {
        pthread_mutex_lock(&mutex);
        int retval = 1;
        for (int i = 0; i < MAXLISTENERS; i++) {
            if (func_table[fromState][toState][i] == NULL) {
                retval = 0;
                func_table[fromState][toState][i] = handle;
                break;
            }
        }
        pthread_mutex_unlock(&mutex);
        return (retval);
    }

    int setPrologueHandler(void *(*handle)(int, int)) {
        pthread_mutex_lock(&mutex);
        prologo_handler = handle;
        pthread_mutex_unlock(&mutex);
        return (1);
    }
};

#endif
