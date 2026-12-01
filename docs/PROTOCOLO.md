# Protocolo de comunicación USB CDC

El STM32 aparece en el PC como un puerto serie virtual (USB CDC). Los parámetros del puerto (baudios, paridad) no influyen: los datos viajan a la velocidad del USB Full Speed. El firmware guarda lo que el PC configura y lo devuelve cuando lo pide, porque algunas aplicaciones fallan si no reciben esa respuesta.

## Reglas generales

| Regla | Detalle |
|---|---|
| Formato | Texto ASCII, una orden por línea |
| Fin de línea | `\n`, `\r` o `\r\n` (se aceptan los tres) |
| Mayúsculas | No importan: `ping` y `PING` son iguales |
| Separador | Uno o más espacios |
| Longitud máxima | 96 caracteres por comando |
| Números | Decimales o hexadecimales con prefijo `0x` (`165` = `0xA5`) |
| Respuesta | Siempre una línea: `OK ...` o `ERR <motivo>`, inmediata |
| Orden | Las respuestas llegan en el mismo orden que los comandos |
| Mensajes espontáneos | Las líneas `ADC ...` del stream y el bloque `DATA ...` que sigue a `ADC BLOCK` |

## Errores

| Respuesta | Causa |
|---|---|
| `ERR UNKNOWN_CMD` | El comando no existe |
| `ERR ARGS` | Faltan o sobran argumentos, o un subcomando no existe |
| `ERR TOO_MANY_ARGS` | Más de 8 palabras |
| `ERR VALUE` | Un número está mal escrito (`abc`, `12x`) |
| `ERR RANGE` | Un número está fuera del rango permitido |
| `ERR CHANNEL` | La salida, el canal o el bus no existe |
| `ERR LINE_TOO_LONG` | La línea pasó de 96 caracteres; se descarta completa |
| `ERR TIMEOUT` | Llegó parte de un comando y pasaron 3 s sin fin de línea |
| `ERR RX_OVERFLOW` | Se llenó el buffer de recepción y se perdieron bytes |
| `ERR BUSY` | Ya hay un bloque `ADC BLOCK` en curso |
| `ERR I2C_NACK` | Ningún dispositivo respondió en esa dirección I2C |
| `ERR I2C_BUS` | SDA o SCL en 0, o error eléctrico del bus; el periférico se reinicia |
| `ERR I2C_TIMEOUT` | La transferencia I2C no terminó a tiempo; el periférico se reinicia |

En todos los casos el firmware sigue funcionando y atiende el siguiente comando.

## Comandos

### Sistema

| Comando | Respuesta | Ejemplo |
|---|---|---|
| `PING` | `OK PONG` | `PING` → `OK PONG` |
| `VER` | `OK ESTACION_ADQ <versión>` | `VER` → `OK ESTACION_ADQ 0.7` |

### Salidas digitales

OUT1 = PC13 (LED de la placa, activo en bajo). OUT2 = PB12 (activo en alto). ON siempre significa "carga encendida", sin importar el nivel eléctrico.

| Comando | Respuesta | Validación |
|---|---|---|
| `OUT <1\|2> ON` | `OK <n> ON` | n = 1 o 2 |
| `OUT <1\|2> OFF` | `OK <n> OFF` | |
| `OUT <1\|2> TOGGLE` | `OK <n> ON\|OFF` (estado después de alternar) | |
| `OUT <1\|2> GET` | `OK <n> ON\|OFF\|BLINK` | |
| `OUT <1\|2> BLINK [ms]` | `OK <n> BLINK` | ms de 50 a 5000, por defecto 500. Ampliación |
| `OUT GET` | `OK 1 <estado> 2 <estado>` | |

ON, OFF y TOGGLE detienen el parpadeo.

### PWM

PWM 1 = TIM3_CH1 en PA6. PWM 2 = TIM4_CH3 en PB8 (servo o PWM genérico).

| Comando | Respuesta | Validación |
|---|---|---|
| `PWM <1\|2> FREQ <Hz> DUTY <%>` | `OK <ch> FREQ <Hz real> DUTY <% real>` | Hz de 1 a 100 000; % de 0 a 100 con un decimal. Los pares pueden ir en cualquier orden, o solo uno |
| `PWM <1\|2> GET` | `OK <ch> FREQ <Hz> DUTY <%>` | |
| `PWM MEAS` | `OK MEAS FREQ <Hz> DUTY <%>` o `OK MEAS NOSIGNAL HIGH\|LOW` | Mide PA8 con TIM1. Requiere el puente PA6 → PA8. Rango de unos 16 Hz a 50 kHz |
| `SERVO <0..180>` | `OK SERVO <grados>` | Pone el PWM 2 a 50 Hz; el pulso avanza en rampa |
| `SERVO GET` | `OK SERVO <actual> <objetivo>` | |

Ejemplo: `PWM 1 FREQ 1000 DUTY 25.5` → `OK 1 FREQ 1000.0 DUTY 25.5`.

La guía propone responder solo `OK`. Aquí se devuelven los valores reales que quedaron en el timer (el ARR es entero, así que la frecuencia real puede diferir un poco de la pedida). La interfaz usa esa respuesta para mostrar los parámetros actuales.

### I2C y expansores PCF8574

| Comando | Respuesta | Validación |
|---|---|---|
| `I2C SCAN [1\|2]` | `OK 0x20 0x21 ...` u `OK NONE` | Bus 1 = I2C1 (PCF8574), bus 2 = I2C2 (OLED). Por defecto 1 |
| `PCF WR <dir> <byte>` | `OK <dir> <byte>` | dir 0x20 a 0x27 o 0x38 a 0x3F; byte de 0 a 255 |
| `PCF RD <dir>` | `OK <dir> <byte leído>` | |

Ejemplos: `PCF WR 0x20 0xA5` → `OK 0x20 0xA5`. `PCF RD 0x21` → `OK 0x21 0xFE` (P0 presionado).

### Secuencias de LEDs (ampliación)

Sobre el PCF8574 0x20. Escribir con `PCF WR` en esa dirección detiene la secuencia.

| Comando | Respuesta | Validación |
|---|---|---|
| `SEQ <1..7> [ms]` | `OK SEQ <n> <ms>` | ms de 50 a 2000 |
| `SEQ STOP` | `OK SEQ STOP` | |
| `SEQ GET` | `OK SEQ <n> <ms> RUN\|STOP` | |

Secuencias: 1 adelante, 2 atrás, 3 ida y vuelta, 4 progresivo, 5 extremos al centro, 6 alternancia, 7 todos encendidos y apagados.

### ADC

Canal 0 = PA1 (potenciómetro), 1 = PA4 (LDR), 2 = PA5 (señal de prueba). Resolución de 12 bits; V = raw × 3,3 / 4095.

| Comando | Respuesta | Validación |
|---|---|---|
| `ADC RD <0\|1\|2>` | `OK <raw> <voltios>` | |
| `ADC RD ALL` | `OK <raw0> <raw1> <raw2>` | |
| `ADC STREAM <ch\|ALL> <ms>` | `OK STREAM <ch> <ms>` y luego, cada ms, `ADC <ch> <raw> <V>` o `ADC ALL <r0> <r1> <r2>` | ms de 10 a 5000 |
| `ADC STOP` | `OK STOP` | Detiene el stream y cancela un bloque en curso |
| `ADC BLOCK <ch> <N> <fs>` | `OK BLOCK <N> <fs>` de inmediato; cuando el bloque está listo llega `DATA <N> <fs real> v1 v2 ... vN` (valores crudos) | N potencia de 2 de 64 a 2048; fs de 100 a 20 000 Hz |
| `ADC FS` | `OK FS <fs programada> <fs medida> <errores ADC>` | fs medida = 0.00 mientras se mide |

Ejemplo: `ADC BLOCK 2 1024 10000` → `OK BLOCK 1024 10000` y después `DATA 1024 10000.00 3512 3508 ... 98`.

Mientras se envía una línea `DATA`, el firmware no procesa comandos nuevos, para que ninguna respuesta quede en medio de los datos. Los comandos que llegan esperan en el buffer de recepción y se atienden al terminar.

Si el PC cierra el puerto (señal DTR en 0), el firmware detiene el stream y cancela el bloque.

## Pantalla OLED (ampliación)

La OLED SSD1306 de 128x64 va en el bus 2 (I2C2: PB10 = SCL, PB3 = SDA, dirección 0x3C). El firmware la enciende solo al arrancar y la redibuja cada 250 ms con el estado del equipo: PWM 1, medición del TIM1, servo o PWM 2, los tres canales del ADC con barras, salidas y secuencia. La imagen se manda por DMA, así que no frena el bucle principal. Si la pantalla no está conectada, el resto del firmware funciona igual y se reintenta cada 2 s.

| Comando | Respuesta | Notas |
|---|---|---|
| `OLED` | `OK OLED ON 0x3C <errores>` u `OK OLED OFF <errores>` | Solo informa el estado y cuántas veces hubo que reiniciar el bus |

`I2C SCAN 2` espera a que termine el envío de la imagen antes de escanear, para no cortar la transferencia.
