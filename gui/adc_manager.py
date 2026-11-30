"""
adc_manager.py
Guarda las muestras que llegan por el stream del ADC, calcula mínimo,
máximo y promedio, y exporta a CSV.
"""
import csv
import time
from collections import deque

VREF = 3.3
FULL_SCALE = 4095


def raw_to_v(raw):
    return raw * VREF / FULL_SCALE


class AdcManager:
    NOMBRES = ["CH0 PA1 potenciómetro", "CH1 PA4 LDR", "CH2 PA5 señal de prueba"]

    def __init__(self, max_muestras=20000):
        self.t0 = None
        self.t = deque(maxlen=max_muestras)
        self.v = [deque(maxlen=max_muestras) for _ in range(3)]   # NaN en los canales que no llegan
        self.raw = [deque(maxlen=max_muestras) for _ in range(3)]
        self.canal = 0

    def clear(self):
        self.t0 = None
        self.t.clear()
        for d in self.v + self.raw:
            d.clear()

    def add_line(self, partes):
        """partes: ['ADC', '0', '2048', '1.650']  o  ['ADC', 'ALL', r0, r1, r2]"""
        ahora = time.monotonic()
        if self.t0 is None:
            self.t0 = ahora
        try:
            if partes[1] == "ALL":
                raws = [int(x) for x in partes[2:5]]
            else:
                ch = int(partes[1])
                raws = [None, None, None]
                raws[ch] = int(partes[2])
        except (ValueError, IndexError):
            return False
        self.t.append(ahora - self.t0)
        for i in range(3):
            r = raws[i]
            self.raw[i].append(r if r is not None else -1)
            self.v[i].append(raw_to_v(r) if r is not None else float("nan"))
        return True

    def stats(self, ch):
        vals = [x for x in self.v[ch] if x == x]     # x == x descarta NaN
        if not vals:
            return None
        return dict(n=len(vals), min=min(vals), max=max(vals), prom=sum(vals) / len(vals))

    def export_csv(self, ruta):
        with open(ruta, "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["t_s", "ch0_raw", "ch0_V", "ch1_raw", "ch1_V", "ch2_raw", "ch2_V"])
            for i, t in enumerate(self.t):
                fila = [f"{t:.4f}"]
                for ch in range(3):
                    r = self.raw[ch][i]
                    fila += ["", ""] if r < 0 else [r, f"{self.v[ch][i]:.4f}"]
                w.writerow(fila)
        return len(self.t)
