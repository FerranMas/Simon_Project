#include <iostream>
#include <vector>
#include <pthread.h>
#include <unistd.h>
#include <cmath>

#include "GPIOuniv.h"
#include "ADC.h"
#include "PWMuniv.h"

using namespace BBB;
using namespace std;

// Components
GPIOuniv* leds[5]; // Yellow(0), Green(1), Blue(2), Red(3), White(4)
GPIOuniv* btns[6]; // Yellow(0), Green(1), Blue(2), Red(3), White(4), Black(5)

ADC* adcSpeed;
ADC* adcTimeout;

PWM* servoSpeed;
PWM* servoTimeout;
PWM* buzzer;

void playTone(int frequency, int duration_us) {
    if (frequency > 0) {
        buzzer->setPeriod((unsigned int)(1000000000 / frequency)); // ns
        buzzer->setDutyCycle((unsigned int)(500000000 / frequency)); // 50% duty
        buzzer->run();
    }
    usleep(duration_us);
    buzzer->stop();
}

int handleBtnPress(int idx) {
    if (idx < 4) { // Color buttons
        string colorNames[] = {"YELLOW", "GREEN", "BLUE", "RED"};
        cout << "[" << colorNames[idx] << "] Button PRESSED! Lighting up LED and playing tone..." << endl;
        leds[idx]->setValue(GPIOuniv::HIGH);
        playTone(440 + idx * 100, 200000);
        leds[idx]->setValue(GPIOuniv::LOW);
    } else if (idx == 4) { // White button (Pause)
        cout << "[WHITE] Start/Pause Button PRESSED! Party mode blink..." << endl;
        for(int i=0; i<3; i++) {
            for(int j=0; j<5; j++) leds[j]->setValue(GPIOuniv::HIGH);
            playTone(800, 100000);
            for(int j=0; j<5; j++) leds[j]->setValue(GPIOuniv::LOW);
            usleep(100000);
        }
    } else if (idx == 5) { // Black button (Reset)
        cout << "[BLACK] Reset Button PRESSED! LED Sweep sequence..." << endl;
        for(int i=0; i<5; i++) {
            leds[i]->setValue(GPIOuniv::HIGH);
            playTone(1000 + i*100, 100000);
            leds[i]->setValue(GPIOuniv::LOW);
        }
    }
    return 0;
}

int btn0(int a) { return handleBtnPress(0); }
int btn1(int a) { return handleBtnPress(1); }
int btn2(int a) { return handleBtnPress(2); }
int btn3(int a) { return handleBtnPress(3); }
int btn4(int a) { return handleBtnPress(4); }
int btn5(int a) { return handleBtnPress(5); }

void* hilo_diales(void* arg) {
    cout << "-> Thread running: Tracking ADC values to move servos in real-time." << endl;
    while(true) {
        int val0 = adcSpeed->readAnalog();
        int val1 = adcTimeout->readAnalog();

        // Map 0-4095 to pulse widths (inverted to match physical layout)
        unsigned int duty0 = 2400000 - ((float)val0 / 4095.0) * (2400000 - 1300000);
        unsigned int duty1 = 2400000 - ((float)val1 / 4095.0) * (2400000 - 1300000);

        servoSpeed->setDutyCycle(duty0);
        servoTimeout->setDutyCycle(duty1);

        usleep(50000); // 50ms update for smooth movement
    }
    return NULL;
}

int main() {
    cout << "=========================================" << endl;
    cout << "===      COOL SIMON HARDWARE TEST     ===" << endl;
    cout << "=========================================" << endl;

    // Init LEDs
    cout << "Initializing Outputs (LEDs)..." << endl;
    leds[0] = new GPIOuniv(GPIOuniv::P9_12); // Yellow
    leds[1] = new GPIOuniv(GPIOuniv::P9_15); // Green
    leds[2] = new GPIOuniv(GPIOuniv::P9_23); // Blue
    leds[3] = new GPIOuniv(GPIOuniv::P9_25); // Red
    leds[4] = new GPIOuniv(GPIOuniv::P9_11); // White

    for(int i=0; i<5; i++) {
        leds[i]->setDirection(GPIOuniv::OUTPUT);
        leds[i]->setValue(GPIOuniv::LOW);
    }

    // Init Buttons
    cout << "Initializing Inputs (Buttons)..." << endl;
    btns[0] = new GPIOuniv(GPIOuniv::P8_11); // Yellow
    btns[1] = new GPIOuniv(GPIOuniv::P8_12); // Green
    btns[2] = new GPIOuniv(GPIOuniv::P8_14); // Blue
    btns[3] = new GPIOuniv(GPIOuniv::P8_15); // Red
    btns[4] = new GPIOuniv(GPIOuniv::P8_16); // White
    btns[5] = new GPIOuniv(GPIOuniv::P8_17); // Black

    for(int i=0; i<6; i++) {
        btns[i]->setDirection(GPIOuniv::INPUT);
        btns[i]->setActiveHigh();
        btns[i]->setEdgeType(GPIOuniv::RISING);
        btns[i]->setDebounceTime(200);
    }

    // Init ADC and PWM
    cout << "Initializing ADC and PWM components..." << endl;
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

    // Assign Callbacks (Now safe because everything is initialized)
    cout << "Assigning button callbacks..." << endl;
    btns[0]->waitForEdge(btn0);
    btns[1]->waitForEdge(btn1);
    btns[2]->waitForEdge(btn2);
    btns[3]->waitForEdge(btn3);
    btns[4]->waitForEdge(btn4);
    btns[5]->waitForEdge(btn5);

    // Startup sequence
    cout << "Running startup sequence..." << endl;
    for(int i=0; i<5; i++) {
        leds[i]->setValue(GPIOuniv::HIGH);
        playTone(300 + i*150, 150000);
        leds[i]->setValue(GPIOuniv::LOW);
    }

    pthread_t t_diales;
    pthread_create(&t_diales, NULL, hilo_diales, NULL);

    cout << "\n>>> EVERYTHING IS READY! <<<" << endl;
    cout << " - Press any colored button to see its LED and hear a tone." << endl;
    cout << " - Press the WHITE button for party mode." << endl;
    cout << " - Press the BLACK button for an LED sweep." << endl;
    cout << " - Turn the Potentiometers to move the Servos in real-time." << endl;
    cout << "Press Ctrl+C to exit." << endl << endl;

    // Continuous raw state polling for debugging
    for (;;) {
        cout << "Raw Button States [Yellow Green Blue Red White Black]: ";
        for(int i=0; i<6; i++) {
            cout << (btns[i]->getValue() == GPIOuniv::HIGH ? "1 " : "0 ");
        }
        cout << "   \r" << flush;
        usleep(100000); // Poll every 100ms
    }

    return 0;
}
