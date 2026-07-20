# Infraestructura de Compilación y Entorno VS Code

Este documento detalla cómo se ha diseñado y estructurado el entorno de compilación cruzada (*cross-compilation*) en Visual Studio Code para el Proyecto Simon en la BeagleBone Black.

## 1. Compilación Cruzada (Cross-Compilation)
Dado que desarrollamos el código en un ordenador anfitrión (generalmente con arquitectura x86_64) pero el programa debe ejecutarse en la BeagleBone Black (arquitectura ARM Cortex-A8), utilizamos un compilador cruzado: `arm-linux-gnueabihf-g++`. 
Esto nos permite aprovechar la velocidad, los IDEs y las herramientas de nuestro PC para generar el código binario, evitando la necesidad de compilar localmente en la BeagleBone, lo cual sería considerablemente más lento.

## 2. El `Makefile` Dinámico
El núcleo de nuestra infraestructura es un `Makefile` muy robusto situado en la raíz del *workspace* (`beagle_workspace`). Este archivo está diseñado para automatizar la inclusión de librerías y la generación de ejecutables sin tener que escribir largos comandos de compilación manualmente.

### A. Gestión de Carpetas (`CARPETAS_EJERCICIOS`)
En lugar de enlazar todos los archivos del repositorio en un único binario enorme, el Makefile utiliza la variable `CARPETAS_EJERCICIOS`. Cada carpeta que añadimos a esta lista es tratada de forma modular como un ejecutable independiente. Por ejemplo:
*   `proyecto_simon/hw_final`: Contiene el código final del juego. El Makefile genera el ejecutable `hw_final_bin`.
*   `proyecto_simon/test_secuencia`: Contiene el test unitario de la lógica de programación orientada a objetos. Genera `test_secuencia_bin`.
*   `proyecto_simon/test_servo`: Contiene la herramienta interactiva de calibración de servos. Genera `test_servo_bin`.

El flujo automático del Makefile entra en cada una de estas carpetas, busca todos los archivos `.cpp` pertenecientes a esa funcionalidad, los compila en archivos objeto `.o`, y finalmente los enlaza en un único ejecutable sufijado como `_bin`.

### B. Inclusión Automática de Librerías Hardware
El Makefile inyecta de forma global y automática los *flags* del compilador (`-I`) necesarios para vincular las librerías hardware proporcionadas por la asignatura. Esto resuelve sin esfuerzo las dependencias de:
*   `GPIOuniv`: Control de pines digitales (Botones y LEDs).
*   `PWMuniv`: Control de señales analógicas por pulsos (Servomotores y Buzzer).
*   `ADC`: Conversión analógico-digital (Potenciómetros).
Además, incluye automáticamente parámetros de enlazado vitales del sistema operativo como `-lpthread`, estrictamente necesario para desplegar nuestra arquitectura concurrente basada en Hilos POSIX y el patrón de diseño `StateMonitor`.

## 3. Integración con Visual Studio Code (`tasks.json`)
Para unificar la experiencia de desarrollo sin depender de ventanas de terminal externas, el `Makefile` se encuentra integrado profundamente en el IDE a través del archivo `.vscode/tasks.json`.

Hemos configurado una tarea global de construcción (Build Task). Al ejecutar esta tarea (normalmente mapeada como "Compilar TODO" o mediante el atajo `Ctrl+Shift+B`):
1.  **Llamada Transparente:** VS Code invoca silenciosamente el comando `make` en el directorio raíz.
2.  **Optimización Incremental:** El Makefile detecta de forma inteligente qué archivos fuente (`.cpp` o `.hpp`) han sido modificados desde la última compilación, rehaciendo únicamente los `.o` desactualizados, lo que ahorra un gran porcentaje de tiempo de compilación.
3.  **Captura de Errores:** Cualquier error de sintaxis o *warning* del compilador de ARM es atrapado por las expresiones regulares nativas de VS Code, resaltando la línea de código exacta con una línea roja y listando el problema en la pestaña inferior de "Problemas" del editor.

## 4. Resumen del Flujo de Trabajo
1. Se redacta la lógica C++ cómodamente en VS Code aprovechando el *IntelliSense*.
2. Se lanza la tarea de compilación integrada del IDE.
3. El código se cruza-compila instantáneamente mediante el Makefile dinámico.
4. Se ejecuta el archivo binario resultante de forma nativa en la arquitectura ARM de la placa BeagleBone Black.
