# Interfaz gráfica

Instalación (una vez, desde la carpeta del proyecto):

    pip install -r requirements.txt

Ejecución:

    python gui\main.py

Para probar la interfaz sin la placa, elegir el puerto "SIM (simulador)".

| Archivo | Responsabilidad |
|---|---|
| main.py | Punto de entrada |
| gui.py | Ventana principal, conexión, bucle de la interfaz y heartbeat |
| serial_manager.py | Puerto serie y hilo lector (cola de líneas) |
| protocol.py | Envío de comandos, emparejamiento de respuestas, stream y DATA |
| adc_manager.py | Muestras del stream, estadísticas y CSV |
| fft_processor.py | Quitar DC, ventana, FFT, eje en Hz, pico dominante |
| config_store.py | Guardar y cargar config.json |
| sim_device.py | Simulador del firmware (solo para pruebas) |
| widgets/ | Una pestaña por archivo |
