"""
Prueba de la etapa 5 (USB CDC y parser).
Uso:  python test_ping.py COM5
"""
import sys
import time

import serial

PUERTO = sys.argv[1] if len(sys.argv) > 1 else "COM5"

PRUEBAS = [
    (b"PING\n", "OK PONG"),
    (b"ping\n", "OK PONG"),                 # minúsculas
    (b"PING\r\n", "OK PONG"),               # fin de línea de Windows
    (b"VER\n", "OK ESTACION_ADQ 0.1"),
    (b"HOLA\n", "ERR UNKNOWN_CMD"),
    (b"PING EXTRA\n", "ERR ARGS"),
    (b"A B C D E F G H I\n", "ERR TOO_MANY_ARGS"),
    (b"X" * 120 + b"\n", "ERR LINE_TOO_LONG"),
    (b"PING\n", "OK PONG"),                 # sigue respondiendo después de los errores
]

with serial.Serial(PUERTO, 115200, timeout=1) as s:
    time.sleep(0.2)
    s.reset_input_buffer()
    fallas = 0
    for enviado, esperado in PRUEBAS:
        s.write(enviado)
        recibido = s.readline().decode(errors="replace").strip()
        ok = recibido == esperado
        fallas += not ok
        print(f"{'OK ' if ok else 'MAL'}  {enviado[:24]!r:30} -> {recibido!r}")

    # Comando incompleto: sin fin de línea, debe llegar ERR TIMEOUT a los 3 s
    s.write(b"PIN")
    s.timeout = 4.5
    recibido = s.readline().decode(errors="replace").strip()
    ok = recibido == "ERR TIMEOUT"
    fallas += not ok
    print(f"{'OK ' if ok else 'MAL'}  {'PIN (sin fin de línea)':30} -> {recibido!r}")

    print("\nTodas las pruebas pasaron" if fallas == 0 else f"\n{fallas} prueba(s) fallaron")
