# Manual de usuario

Estación de adquisición y control con STM32F411 Black Pill. Este manual explica cómo dejar el equipo funcionando y qué se puede hacer en cada pestaña de la interfaz. Los detalles de los comandos están en `PROTOCOLO.md` y el cableado en `CONEXIONES.md`.

## 1. Lo que se necesita

- Placa Black Pill STM32F411CEU6 con el firmware `estacion_adq` (versión 0.6) grabado.
- Cable USB-C de datos (algunos cables solo cargan y el puerto no aparece).
- Computador con Windows, Linux o macOS y Python 3.10 o más nuevo.
- Para el servo, una fuente de 5 V aparte (por ejemplo, un 7805 alimentado con 12 V) con la tierra unida a la de la placa.

## 2. Instalación

Desde la carpeta del repositorio:

```
pip install -r requirements.txt
python gui/main.py
```

En Windows el puerto aparece como `COMx`; en Linux como `/dev/ttyACM0`. No hace falta instalar drivers en Windows 10 u 11.

Si no hay placa a mano, se puede elegir el puerto `SIM (simulador)`, que responde como el equipo real y sirve para conocer la interfaz.

## 3. Puesta en marcha

1. Armar el circuito según `CONEXIONES.md`. Para medir el PWM hay que poner el puente de PA6 a PA8.
2. Conectar la placa por USB. El LED de la placa (OUT1) queda apagado al arrancar.
3. Abrir la interfaz, elegir el puerto en la pestaña Conexión y pulsar Conectar.
4. Si en la pestaña Conexión aparece la versión `ESTACION_ADQ 0.6`, el enlace está bien. Si dice "Sin respuesta del equipo", el puerto abrió pero la placa no contestó: revisar que el firmware esté grabado.

La configuración de la ventana (puerto, frecuencias, períodos) se guarda en `gui/config.json` con el botón Guardar configuración, y se puede volver a mandar a la placa con Aplicar configuración guardada al equipo.

## 4. Pestañas

### Conexión

Lista los puertos disponibles, conecta y desconecta. El registro muestra cada comando enviado y su respuesta. En Comando manual se puede escribir cualquier comando del protocolo, por ejemplo `PWM 1 GET`, y ver la respuesta tal cual.

La velocidad en baudios no aplica: con USB CDC los datos viajan a la velocidad del USB.

Si se desconecta el cable con la interfaz abierta, el PING que se envía cada 2 s deja de responder y la interfaz pasa a Desconectado. Al volver a conectar el cable basta con pulsar Conectar otra vez.

### GPIO y PWM

- Salidas digitales: OUT1 es el LED de la placa (PC13) y OUT2 está en PB12. Cada una tiene ON, OFF y TOGGLE (cambia una vez). Parpadear la deja alternando sola con el período elegido (50 a 5000 ms) hasta que se pulse ON u OFF.
- PWM 1 (PA6): se escribe la frecuencia (1 a 100 000 Hz) y el ciclo de trabajo (0 a 100 %) y se pulsa Aplicar. El campo Actual muestra lo que la placa configuró de verdad, que puede diferir un poco de lo pedido por la resolución del timer.
- Medir con TIM1: lee la frecuencia y el ciclo de trabajo que llegan a PA8. Si aparece `NOSIGNAL`, falta el puente PA6 a PA8. Medir cada segundo repite la medición sola.
- PWM 2 y servo (PB8): con Servo (grados) se elige un ángulo de 0 a 180; el servo llega en rampa, sin saltos bruscos. Mover el servo pone el canal 2 a 50 Hz; si luego se aplica una frecuencia, el canal 2 vuelve a ser un PWM normal.

### I2C

- Escanear bus 1 (PCF8574) busca dispositivos en I2C1. Lo normal es ver `0x20` y `0x21`.
- Escanear bus 2 (OLED) revisa el bus reservado para la pantalla. Si no hay nada conectado puede responder `ERR I2C_BUS`; eso es normal sin pull-ups en ese bus.
- Escribir y Leer trabajan sobre el expansor de la dirección elegida. Los LEDs del expansor 0x20 encienden cuando su bit vale 0, así que `0xFF` los apaga todos y `0x00` los enciende todos.
- Leer cada 300 ms repite la lectura del expansor sola, útil para ver los pulsadores.
- Secuencias de LEDs: hay siete (1 a 7) con período de 50 a 2000 ms. Iniciar las arranca y Detener las para.
- Pulsadores del expansor 0x21: P0 inicia o detiene la secuencia, P1 pasa a la siguiente, P2 la acelera y P3 la frena. El botón KEY de la placa también la inicia o la detiene.

### ADC

- Lectura instantánea muestra el valor crudo (0 a 4095) y el voltaje de los tres canales: CH0 potenciómetro (PA1), CH1 LDR (PA4) y CH2 PWM 1 a través de 1 kΩ (PA5).
- Adquisición continua grafica los canales elegidos con el período indicado. Ventana (s) fija cuántos segundos se ven en la gráfica.
- Exportar CSV guarda los datos de la gráfica con su marca de tiempo, para abrirlos en Excel o en Python.

Ojo con el canal 2: si la frecuencia del PWM es múltiplo exacto de la tasa de lectura, la señal parece constante. No es una falla, es aliasing (ver la sección de pruebas del informe).

### FFT

1. Elegir el canal (normalmente CH2 para ver el PWM), la fs (100 a 20 000 Hz), N (64 a 2048) y la ventana (Hann, Hamming o rectangular).
2. Pulsar Adquirir. Arriba se ve el bloque en el tiempo y abajo el espectro.
3. Frecuencia dominante indica dónde está el pico más alto, con su incertidumbre de ±Δf/2, y su amplitud.
4. Repetir adquiere bloques seguidos. La casilla dB cambia la escala del espectro y Exportar CSV guarda el bloque y su espectro.

La línea inferior recuerda las dos cuentas que importan: Δf = fs/N es la separación entre puntos del espectro y fs/2 es la frecuencia más alta que se puede ver sin aliasing. Si aparece "El bloque no llegó a tiempo", se puede volver a pulsar Adquirir; suele pasar si se desconectó la placa en medio de la captura.

### Diagnóstico

Cuenta comandos enviados, respuestas OK, errores, respuestas tardías y líneas de stream. Medir latencia (PING) mide cuánto tarda la placa en contestar. Consultar fs muestra la fs programada, la fs medida con el contador DWT y los errores del ADC (una fs medida de 0.00 significa que todavía está midiendo). El panel de eventos guarda los avisos de conexión, desconexión y errores.

## 5. Problemas comunes

| Lo que pasa | Qué revisar |
|---|---|
| El puerto no aparece | Cable de solo carga, o la placa está en modo DFU. Desconectar, soltar BOOT0 y volver a conectar |
| `Medido: NOSIGNAL` | Falta el puente PA6 a PA8 o el PWM 1 está en 0 % o 100 % |
| El servo zumba y no se mueve | Se está alimentando del USB. Usar la fuente de 5 V aparte con GND común |
| `ERR I2C_NACK` | El expansor no responde en esa dirección: revisar A0 a A2, VCC y las pull-ups |
| `ERR I2C_BUS` en el bus 1 | SDA o SCL quedaron en 0: revisar cortos y que el expansor tenga alimentación |
| El ADC marca siempre 0 o 4095 | El pin está en el aire o unido a GND o 3V3. Revisar el divisor o el potenciómetro |
| Los LEDs del expansor están al revés | Es lo esperado: encienden con el bit en 0 |
