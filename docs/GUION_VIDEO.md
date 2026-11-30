# Guion del video (2 a 3 minutos)

Grabar la pantalla con OBS (o la grabadora de Windows con Win+Alt+R) y, en las partes marcadas, el montaje con el celular. Lo más cómodo es grabar por tramos y unirlos después. Los tiempos son aproximados.

Antes de grabar: placa conectada, servo con su fuente de 5 V, puente PA6 a PA8 puesto, interfaz cerrada y la configuración guardada borrada si se quiere mostrar el arranque desde cero.

| Tiempo | Imagen | Qué decir |
|---|---|---|
| 0:00 a 0:15 | Celular: el montaje completo, recorriendo de la placa a los PCF8574, el servo y los LEDs | "Este es el trabajo final de Sistemas Embebidos: una estación de adquisición y control con la STM32F411. Se conecta al PC por USB como puerto serie, y desde una interfaz en Python manejo salidas, PWM, un servo, dos expansores I2C y tres canales del ADC." |
| 0:15 a 0:30 | Pantalla: abrir la interfaz, elegir el puerto, Conectar. Que se vea la versión 0.6 y el registro | "Al conectar, la interfaz pide la versión. Cada comando tiene una sola respuesta, OK o ERR, y llega en el mismo orden en que se envió." |
| 0:30 a 0:55 | GPIO y PWM: OUT1 ON y luego Parpadear. PWM 1 a 1000 Hz y 25 %, Aplicar, Medir con TIM1. Mover el servo a 0, 90 y 180 | "El LED de la placa es OUT1. El PWM 1 sale por PA6 y, con un puente a PA8, el TIM1 en modo captura mide frecuencia y ciclo útil: pedí 1000 Hz al 25 % y eso es lo que mide. El servo va en el canal 2 a 50 Hz, con una rampa para que no salte." (cortar a celular 3 s mostrando el servo girando) |
| 0:55 a 1:20 | I2C: Escanear bus 1, escribir 0x00 y 0xFF en 0x20. Iniciar la secuencia 3. Celular: los LEDs y presionar un pulsador del PCF | "El escaneo encuentra los expansores. Los LEDs encienden con el bit en cero porque el PCF8574 absorbe corriente mucho mejor de lo que la entrega. Los pulsadores del segundo expansor avisan por el pin INT, que llega a una interrupción en PB1, y con ellos cambio la secuencia." |
| 1:20 a 1:45 | ADC: Adquisición continua de los tres canales; mover el potenciómetro y tapar el LDR con la mano. Mostrar Exportar CSV | "El ADC convierte los tres canales en modo scan, disparado por el TIM2, y el DMA guarda las muestras sin usar la CPU. Aquí se ve el potenciómetro, el LDR cuando lo tapo y el PWM filtrado. Los datos se pueden exportar a CSV." |
| 1:45 a 2:25 | FFT: canal 2, fs 2000, N 1024, Hann, Adquirir con el PWM a 500 Hz. Cambiar a rectangular. Luego PWM a 1500 Hz y Adquirir otra vez | "Para la FFT pido un bloque de 1024 muestras a 2000 Hz. El pico sale en 498 Hz porque la resolución es fs sobre N, casi 2 Hz. Con la ventana rectangular se ensancha por la fuga espectral. Y si pongo el PWM en 1500 Hz, que pasa de fs/2, el pico aparece en 500 Hz: eso es aliasing." |
| 2:25 a 2:45 | Diagnóstico: mostrar los contadores sin tardías. Desconectar el cable y que se vea el cambio de estado; reconectar | "En diagnóstico se ve que no hay respuestas perdidas ni tardías. Si desconecto el cable, el PING periódico lo detecta y la interfaz lo avisa sin trabarse." |
| 2:45 a 3:00 | Celular o pantalla con el repositorio en GitHub | "El código del firmware, la interfaz, los scripts de prueba, el manual y el informe están en el repositorio. Gracias." |

Consejos para la grabación:

- Subir el zoom de la pantalla o grabar solo la ventana de la interfaz, para que se lean los números.
- Hablar sobre lo que se está viendo en ese momento; si un tramo queda largo, es mejor cortar la explicación que acelerar el video.
- Si el segundo PCF8574 no llega a tiempo, mostrar el pulsador en P4 del expansor 0x20 leyendo con Leer cada 300 ms (0xFF suelto, 0xEF presionado) y decirlo así en el video.
