"""
Lee el PCF8574 0x20 durante 10 s y muestra el valor cada vez que cambia.
Sirve para probar un pulsador conectado entre P4 y GND.
Uso:  python tools\\test_boton.py COM5
"""
import sys
import time

import serial

puerto = sys.argv[1] if len(sys.argv) > 1 else "COM5"

with serial.Serial(puerto, 115200, timeout=1) as s:
    time.sleep(0.2)
    s.reset_input_buffer()
    s.write(b"SEQ STOP\n")
    s.readline()
    s.write(b"PCF WR 0x20 0xFF\n")           # todo en 1: P4 queda como entrada
    print(s.readline().decode().strip())

    print("Presiona y suelta el pulsador de P4 durante 10 s...")
    anterior = None
    fin = time.time() + 10
    while time.time() < fin:
        s.write(b"PCF RD 0x20\n")
        valor = s.readline().decode().strip()
        if valor != anterior:
            byte = int(valor.split()[-1], 16)
            p4 = "PRESIONADO" if (byte & 0x10) == 0 else "suelto"
            print(f"{valor}   bits {byte:08b}   P4 {p4}")
            anterior = valor
        time.sleep(0.1)
