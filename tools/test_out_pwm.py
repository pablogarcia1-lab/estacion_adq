"""
Prueba de OUT, PWM, medición con TIM1 y servo.
Requiere el puente PA6 -> PA8 para que el TIM1 mida el PWM 1.

Uso:  python test_out_pwm.py COM5
Genera tools/resultados_pwm.csv con la tabla teórico vs. medido para el informe.
"""
import csv
import sys
import time

import serial

PUERTO = sys.argv[1] if len(sys.argv) > 1 else "COM5"


def cmd(s, texto, espera=0.0):
    s.write((texto + "\n").encode())
    resp = s.readline().decode(errors="replace").strip()
    if espera:
        time.sleep(espera)
    return resp


def num(resp, clave):
    partes = resp.split()
    return float(partes[partes.index(clave) + 1])


with serial.Serial(PUERTO, 115200, timeout=1) as s:
    time.sleep(0.2)
    s.reset_input_buffer()

    print("== Salidas digitales (mira los LEDs) ==")
    for c in ["OUT 1 ON", "OUT 2 ON", "OUT GET", "OUT 1 TOGGLE", "OUT 2 OFF",
              "OUT GET", "OUT 3 ON", "OUT 1 PRENDE", "OUT 1 OFF"]:
        print(f"{c:16} -> {cmd(s, c, 0.4)}")

    print("\n== Errores de PWM ==")
    for c in ["PWM 3 FREQ 100", "PWM 1 FREQ 0", "PWM 1 FREQ 200000",
              "PWM 1 DUTY 101", "PWM 1 DUTY abc", "PWM 1 FREQ", "PWM 1 GET"]:
        print(f"{c:20} -> {cmd(s, c)}")

    print("\n== PWM 1: programado vs. medido por TIM1 ==")
    filas = []
    for f in [20, 50, 100, 500, 1000, 2000, 5000, 10000, 20000]:
        for d in [10, 50, 90]:
            prog = cmd(s, f"PWM 1 FREQ {f} DUTY {d}", 0.3)
            meas = cmd(s, "PWM MEAS")
            if "NOSIGNAL" in meas:
                print(f"{f:6} Hz {d:3} %  -> {meas}")
                continue
            fr, dr = num(prog, "FREQ"), num(prog, "DUTY")
            fm, dm = num(meas, "FREQ"), num(meas, "DUTY")
            ef = abs(fm - fr) / fr * 100
            print(f"{f:6} Hz {d:3} %  real {fr:9.1f} Hz {dr:5.1f} %   "
                  f"medido {fm:9.1f} Hz {dm:5.1f} %   error f {ef:5.2f} %")
            filas.append([f, d, fr, dr, fm, dm, round(abs(fm - fr), 2), round(ef, 3),
                          round(abs(dm - dr), 2)])

    print("\n== Casos sin flancos ==")
    print("DUTY 0   ->", cmd(s, "PWM 1 FREQ 1000 DUTY 0", 0.3), "|", cmd(s, "PWM MEAS"))
    print("DUTY 100 ->", cmd(s, "PWM 1 DUTY 100", 0.3), "|", cmd(s, "PWM MEAS"))
    cmd(s, "PWM 1 FREQ 1000 DUTY 50")

    print("\n== Servo (si está conectado debe moverse despacio) ==")
    for c in ["SERVO 0", "SERVO GET", "SERVO 180", "SERVO 90", "SERVO 200", "SERVO GET"]:
        print(f"{c:12} -> {cmd(s, c, 1.2)}")

with open("tools/resultados_pwm.csv", "w", newline="") as fcsv:
    w = csv.writer(fcsv)
    w.writerow(["f_pedida_Hz", "duty_pedido_%", "f_real_Hz", "duty_real_%",
                "f_medida_Hz", "duty_medido_%", "error_abs_f_Hz", "error_f_%",
                "error_abs_duty_pts"])
    w.writerows(filas)
print("\nTabla guardada en tools/resultados_pwm.csv")
