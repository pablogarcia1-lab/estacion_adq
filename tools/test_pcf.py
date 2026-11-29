"""
Prueba de I2C SCAN, PCF WR / PCF RD y secuencias de LEDs.
Conexión: PCF8574 en 0x20 (A2 A1 A0 = 000) con LEDs en P0..P3 (activos en bajo).
Si ya está el segundo PCF8574 en 0x21 con pulsadores, también se prueba.

Uso:  python test_pcf.py COM5
"""
import sys
import time

import serial

PUERTO = sys.argv[1] if len(sys.argv) > 1 else "COM5"


def cmd(s, texto, espera=0.0):
    s.write((texto + "\n").encode())
    resp = s.readline().decode(errors="replace").strip()
    print(f"{texto:22} -> {resp}")
    if espera:
        time.sleep(espera)
    return resp


with serial.Serial(PUERTO, 115200, timeout=1) as s:
    time.sleep(0.2)
    s.reset_input_buffer()

    print("== Escaneo ==")
    cmd(s, "I2C SCAN")
    cmd(s, "I2C SCAN 2")

    print("\n== Escritura y lectura de los 8 bits (mira los LEDs: encienden con 0) ==")
    for valor in ["0xFE", "0xFD", "0xFB", "0xF7", "0xF0", "0xFF", "0xA5", "0x5A"]:
        cmd(s, f"PCF WR 0x20 {valor}")
        cmd(s, "PCF RD 0x20", 0.6)

    print("\n== Errores ==")
    for c in ["PCF WR 0x10 0x00", "PCF WR 0x20 300", "PCF WR 0x20 abc",
              "PCF RD 0x27", "PCF BORRA 0x20", "I2C SCAN 3"]:
        cmd(s, c)

    print("\n== Segundo expansor (pulsadores en 0x21) ==")
    r = cmd(s, "PCF RD 0x21")
    if r.startswith("OK"):
        print("   Presiona y suelta los pulsadores durante 5 s...")
        anterior = None
        fin = time.time() + 5
        while time.time() < fin:
            s.write(b"PCF RD 0x21\n")
            v = s.readline().decode().strip()
            if v != anterior:
                print("   ", v)
                anterior = v
            time.sleep(0.1)
    else:
        print("   (todavía no está conectado)")

    print("\n== Secuencias (3 s cada una) ==")
    for n in range(1, 8):
        cmd(s, f"SEQ {n} 150", 3)
    cmd(s, "SEQ GET")
    cmd(s, "SEQ STOP")
    cmd(s, "SEQ 9")

    print("\n== Botón KEY de la placa ==")
    print("   Presiona KEY: la secuencia debe arrancar. Vuelve a presionarlo para detenerla.")
    cmd(s, "SEQ GET", 4)
    cmd(s, "SEQ GET")
