# Estación de adquisición y control con STM32F411

Trabajo final de Sistemas Embebidos. Una Black Pill STM32F411 se comunica por USB CDC con una interfaz gráfica en Python. Desde la interfaz se controlan dos salidas digitales, dos canales PWM (uno de ellos para un servo), dos expansores PCF8574 por I2C, y se adquieren señales analógicas que se grafican en tiempo real y se analizan con FFT.

## Contenido del repositorio

| Carpeta | Qué hay |
|---|---|
| `Core/` | Firmware: código generado por CubeMX y módulos propios en C++ |
| `USB_DEVICE/`, `Middlewares/`, `Drivers/` | Librerías de ST (USB, HAL) |
| `estacion_adq.ioc` | Configuración completa de CubeMX (reloj, pines, periféricos) |
| `gui/` | Interfaz gráfica en Python |
| `tools/` | Scripts de prueba y resultados de las mediciones (CSV y gráficas) |
| `docs/` | Protocolo, conexiones, arquitectura, manual de usuario y guion del video |
| `informe/` | Informe en LaTeX (`informe.tex`), figuras y PDF |

## Requisitos

| Parte | Requisito |
|---|---|
| Firmware | STM32CubeIDE 1.x con el paquete STM32Cube FW_F4 V1.28 |
| Programación | ST-Link V2 por SWD |
| Interfaz | Python 3.10 o posterior |
| Sistema | Probado en Windows 11 (el STM32 aparece como "Dispositivo serie USB", sin instalar drivers) |

## Firmware: compilar y cargar

1. En STM32CubeIDE: File → Import → General → Existing Projects into Workspace, y elegir esta carpeta.
2. Compilar con Project → Build Project.
3. Conectar el ST-Link (SWDIO, SWCLK, GND) y el cable USB-C de la placa.
4. Run → Run As → STM32 C/C++ Application.
5. En el Administrador de dispositivos debe aparecer un puerto "Dispositivo serie USB (COMx)".

## Interfaz gráfica: instalar y ejecutar

Desde la carpeta del repositorio:

    pip install -r requirements.txt
    python gui\main.py

Elegir el puerto COM de la placa y presionar Conectar. Para probar la interfaz sin la placa, elegir "SIM (simulador)".

## Pruebas por línea de comandos

    python tools\test_ping.py COM5      protocolo y manejo de errores
    python tools\test_out_pwm.py COM5   salidas, PWM, medición con TIM1, servo
    python tools\test_pcf.py COM5       escaneo I2C, PCF8574, secuencias
    python tools\test_adc.py COM5       ADC, stream, bloques y FFT (genera gráficas)

## Documentación

| Archivo | Contenido |
|---|---|
| `docs/PROTOCOLO.md` | Todos los comandos, respuestas, rangos y errores |
| `docs/CONEXIONES.md` | Tabla de pines, circuitos, pull-ups, direcciones I2C |
| `docs/ARQUITECTURA.md` | Diagrama de bloques, módulos del firmware y de la GUI |
| `docs/MANUAL_USUARIO.md` | Cómo instalar y usar la interfaz, pestaña por pestaña |
| `docs/GUION_VIDEO.md` | Guion del video de demostración |
| `informe/informe.pdf` | Informe final |

## Requisitos de la guía y ampliaciones

| Requisito | Estado |
|---|---|
| USB CDC con protocolo ASCII y respuestas de error | Implementado |
| Dos PCF8574 con direcciones distintas (escritura, lectura, escaneo) | Implementado (0x20 LEDs, 0x21 pulsadores) |
| ADC: lectura, voltios, gráfica, fs configurable, inicio y detención | Implementado |
| FFT con ventana, sin DC, eje en Hz, pico dominante | Implementado en Python, validado con señal conocida |
| Dos salidas digitales | Implementado |
| PWM con frecuencia y ciclo configurables | Implementado |

Ampliaciones: segundo canal PWM y control de servo con rampa; medición del PWM con TIM1; ADC de tres canales con DMA disparado por timer; medición de la fs real con el contador DWT; exportación a CSV; guardado de configuración; secuencias de LEDs con pulsadores e interrupciones; modo de parpadeo en las salidas; detección de desconexión y heartbeat en la GUI; simulador del firmware.
