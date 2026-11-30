"""
Prueba del ADC: lectura, stream, bloques y una primera FFT con la señal de prueba.

Conexiones:
  - Potenciómetro: extremos a 3V3 y GND, cursor a PA1 (canal 0)
  - (opcional) LDR + 10 kΩ en PA4 (canal 1)
  - Resistencia de 1 kΩ de PA6 (PWM 1) a PA5 (canal 2): señal de prueba

Uso:  python tools\\test_adc.py COM5
Requiere:  pip install numpy matplotlib
Genera en tools/: fft_<f>Hz.png, bloque_<f>Hz.csv y resultados_fft.csv
"""
import csv
import sys
import time

import numpy as np
import serial

try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
except ImportError:
    plt = None

PUERTO = sys.argv[1] if len(sys.argv) > 1 else "COM5"
VREF = 3.3


def cmd(s, texto, espera=0.0, mostrar=True):
    s.write((texto + "\n").encode())
    resp = s.readline().decode(errors="replace").strip()
    if mostrar:
        print(f"{texto:26} -> {resp}")
    if espera:
        time.sleep(espera)
    return resp


def bloque(s, canal, n, fs):
    """Pide un bloque y devuelve (fs_real, muestras en voltios)."""
    s.write(f"ADC BLOCK {canal} {n} {fs}\n".encode())
    s.timeout = 3 + 2 * n / fs
    ok = s.readline().decode(errors="replace").strip()          # OK BLOCK <N> <fs>
    if not ok.startswith("OK BLOCK"):
        raise RuntimeError(f"bloque rechazado: {ok}")
    linea = s.readline().decode(errors="replace").strip()
    s.timeout = 1
    partes = linea.split()
    if not partes or partes[0] != "DATA":
        raise RuntimeError(f"respuesta inesperada: {linea[:60]}")
    n_rx, fs_real = int(partes[1]), float(partes[2])
    datos = np.array([int(v) for v in partes[3:]], dtype=float)
    assert len(datos) == n_rx == n, f"llegaron {len(datos)} muestras de {n}"
    return fs_real, datos * VREF / 4095


def fft(v, fs):
    """Quita DC, aplica ventana Hann y devuelve (frecuencias, magnitud en V)."""
    n = len(v)
    x = v - v.mean()
    w = np.hanning(n)
    X = np.fft.rfft(x * w)
    # Corrección de amplitud: 2/N por ser espectro de un lado, y dividir por la ganancia de la ventana
    mag = np.abs(X) * 2 / np.sum(w)
    f = np.fft.rfftfreq(n, 1 / fs)
    return f, mag


with serial.Serial(PUERTO, 115200, timeout=1) as s:
    time.sleep(0.2)
    s.reset_input_buffer()
    cmd(s, "ADC STOP")

    print("== Lecturas instantáneas (mueve el potenciómetro) ==")
    for _ in range(5):
        cmd(s, "ADC RD 0", 0.5)
    cmd(s, "ADC RD ALL")
    cmd(s, "ADC FS")

    print("\n== Errores ==")
    for c in ["ADC RD 5", "ADC STREAM 0 5", "ADC BLOCK 2 1000 10000",
              "ADC BLOCK 2 1024 50000", "ADC BLOCK ALL 512 1000", "ADC XX"]:
        cmd(s, c)

    print("\n== Stream del canal 0 cada 50 ms durante 2 s ==")
    cmd(s, "ADC STREAM 0 50")
    t0 = time.time()
    lineas = []
    while time.time() - t0 < 2:
        l = s.readline().decode().strip()
        if l.startswith("ADC "):
            lineas.append(l)
    cmd(s, "ADC STOP", 0.2)
    s.reset_input_buffer()
    print(f"   {len(lineas)} muestras en 2 s (esperadas ~40). Primeras: {lineas[:3]}")

    print("\n== FFT de la señal de prueba (PWM 1 -> 1 kΩ -> PA5) ==")
    filas = []
    pruebas = [  # (f_pwm, fs, N, comentario)
        (100, 2000, 512, "normal"),
        (500, 10000, 1024, "normal"),
        (1000, 10000, 1024, "normal"),
        (2000, 20000, 2048, "normal"),
        (1500, 2000, 1024, "aliasing: f > fs/2"),
    ]
    for f_pwm, fs, n, nota in pruebas:
        cmd(s, f"PWM 1 FREQ {f_pwm} DUTY 50", 0.2, mostrar=False)
        fs_real, v = bloque(s, 2, n, fs)
        f, mag = fft(v, fs_real)
        k = np.argmax(mag[1:]) + 1               # se ignora el bin 0 (DC)
        df = fs_real / n
        esperado = f_pwm if f_pwm <= fs_real / 2 else abs(f_pwm - round(f_pwm / fs_real) * fs_real)
        err = abs(f[k] - esperado)
        print(f"   PWM {f_pwm:5} Hz  fs {fs_real:8.2f}  N {n:4}  Δf {df:6.2f} Hz  "
              f"pico {f[k]:8.2f} Hz  amp {mag[k]:.3f} V  esperado {esperado:7.1f}  "
              f"error {err:6.2f} Hz  ({nota})")
        filas.append([f_pwm, fs_real, n, round(df, 3), round(fs_real / 2, 1), round(f[k], 2),
                      round(mag[k], 4), esperado, round(err, 2), nota])

        with open(f"tools/bloque_{f_pwm}Hz.csv", "w", newline="") as fc:
            w = csv.writer(fc)
            w.writerow(["n", "t_s", "v"])
            for i, val in enumerate(v):
                w.writerow([i, i / fs_real, round(val, 4)])

        if plt is not None:
            fig, (a1, a2) = plt.subplots(2, 1, figsize=(9, 6))
            t = np.arange(n) / fs_real * 1000
            a1.plot(t[: min(n, 200)], v[: min(n, 200)])
            a1.set_xlabel("t (ms)"); a1.set_ylabel("V"); a1.set_title(f"PWM {f_pwm} Hz, fs = {fs_real:.0f} Hz")
            a2.plot(f, mag)
            a2.axvline(f[k], ls="--", c="r")
            a2.set_xlabel("f (Hz)"); a2.set_ylabel("|V|")
            a2.set_title(f"Espectro (Hann, sin DC). Pico {f[k]:.1f} Hz, Δf = {df:.2f} Hz, fs/2 = {fs_real/2:.0f} Hz")
            fig.tight_layout()
            fig.savefig(f"tools/fft_{f_pwm}Hz.png", dpi=110)
            plt.close(fig)

    cmd(s, "PWM 1 FREQ 1000 DUTY 50", mostrar=False)
    cmd(s, "ADC FS")
    cmd(s, "PING")

with open("tools/resultados_fft.csv", "w", newline="") as fc:
    w = csv.writer(fc)
    w.writerow(["f_pwm_Hz", "fs_Hz", "N", "delta_f_Hz", "f_nyquist_Hz", "pico_Hz",
                "amplitud_V", "esperado_Hz", "error_Hz", "nota"])
    w.writerows(filas)
print("\nResultados en tools/resultados_fft.csv" + ("" if plt is None else " y gráficas tools/fft_*.png"))
