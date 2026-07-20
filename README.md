# Multi-Threaded "Simon Says" Embedded System on BeagleBone Black

This repository contains the complete design and implementation of a physical "Simon Says" gaming machine controlled by the BeagleBone Black (BBB) embedded platform (ARM Cortex-A8 architecture). The project leverages a robust multi-threaded object-oriented C++ architecture and strict hardware/software co-design principles.

---

## Software Architecture and Concurrency

Rather than relying on resource-heavy active polling, the system is entirely event-driven. It coordinates asynchronous real-time tasks using POSIX Threads (pthreads) and the Monitor Design Pattern via a thread-safe StateMonitor class.

### Finite State Machine (FSM)
The system lifecycle is managed deterministically through four principal states:
1. START (ESTADO_INICIO): Absolute standby mode waiting for the user to press the Start/Pause button.
2. DISPLAY (ESTADO_MOSTRAR): Exclusive machine control. It generates an incremental random color pattern, flashes the corresponding physical LEDs, and emits distinct audio tones. Player inputs are safely ignored in this state.
3. INPUT (ESTADO_INTRODUCIR): The player's turn. The reader thread monitors hardware interrupts passively. It implements a strict user input countdown timer using an absolute time reference via pthread_cond_timedwait.
4. GAME_OVER (ESTADO_GAME_OVER): Triggers a deep-tone losing sequence, purges data buffers, resets the current progression, and returns the machine to the standby state.

### Concurrent Threads Layout
- Playback Thread (hilo_reproductor): Awakens exclusively on ESTADO_MOSTRAR to process sequence generation and audiovisual playback.
- Evaluation Thread (hilo_lector): Awakens on ESTADO_INTRODUCIR to handle asynchronous FIFO inputs via thread-safe queues (std::queue) protected by mutexes and condition variables.
- Losing Thread (hilo_animacion): Coordinates the game-over sequence and cleans memory states atomically.
- Difficulty Manager Thread (hilo_diales): An isolated, asynchronous thread running continuously (every 100ms). It reads the onboard ADCs linked to the difficulty potentiometers to map and adjust the game speed and input timeouts in real-time. Concurrently, it updates the physical servomotors using PWM duty-cycle modulation to provide immediate mechanical visual feedback.

---

## Hardware Design and Circuit Protections

The hardware layer was built defensively to preserve the electric integrity of the BeagleBone Black:
- Analog Input Protection: The BeagleBone's ADCs possess a strict voltage tolerance of 1.8V. To avoid destruction, the potentiometers are tied exclusively to the board's internal regulated VDD_ADC (1.8V) reference and isolated analog ground (GNDA_ADC).
- Power Isolation Stage: High-brightness LEDs are switched via 2N7000 N-Channel MOSFET transistors (Low-side switching). This isolates the power draw to an external circuit, ensuring currents do not traverse directly through the BBB's GPIO pins.
- Hardware-Level Debouncing: Mechanical pushbuttons introduce transient electrical noise. This is mitigated at the Linux kernel level by enforcing a setDebounceTime(200) filter on edge-triggered interrupts.

---

## Infrastructure and Automated Test Harness

- Cross-Compilation Suite: Code is edited on a host PC (x86_64) using arm-linux-gnueabihf-g++ via an optimized VS Code toolchain build task (tasks.json / Ctrl+Shift+B) and dynamic Makefile modules.
- Advanced Simulation Engine (simon_sim.cpp): Implements comprehensive I/O Mocking. It replaces hardware interrupts and registers with non-blocking standard terminal inputs (getch()) and descriptive console logging, allowing developers to test multi-threaded logic anywhere without physical connections.
- Automated Integration Tests (Python):
  - test_simon_sim.py: Emulates a virtual player using pseudo-terminals (pty) and os.fork() to pass through gameplay paths, verifying the FSM is mathematically robust against deadlocks.
  - test_pause_timeout.py: Asserts a complex Blind Corner Bug condition, ensuring that the strict gameplay countdown clock is properly suspended and re-calculated when the user activates the hardware Pause flag.

---
