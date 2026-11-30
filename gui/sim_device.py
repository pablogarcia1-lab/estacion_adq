"""
sim_device.py
Simulador del firmware para probar la interfaz sin la placa.
Imita la API de pyserial que usa SerialManager (in_waiting, read, write,
close) y responde con el mismo protocolo que el firmware real.

No forma parte del sistema embebido: es una herramienta de desarrollo.
"""
import math
import threading
import time

import numpy as np


class SimSerial:
    def __init__(self):
        self._out = bytearray()
        self._lock = threading.Lock()
        self._inbuf = b""
        self.out = [False, False]
        self.pwm = [[1000, 500], [50, 75]]      # [Hz, por mil]
        self.servo = 90
        self.pcf = {0x20: 0xFF, 0x21: 0xFF}
        self.seq = [1, 200, False]
        self.stream = None                       # (canal, ms, próximo envío)
        self.t0 = time.monotonic()

    # ---------- API tipo pyserial ----------
    @property
    def in_waiting(self):
        self._tick()
        with self._lock:
            return len(self._out)

    def read(self, n=1):
        self._tick()
        with self._lock:
            if not self._out:
                pass
            data = bytes(self._out[:n])
            del self._out[:n]
        if not data:
            time.sleep(0.01)
        return data

    def write(self, data):
        self._inbuf += data
        while b"\n" in self._inbuf:
            linea, self._inbuf = self._inbuf.split(b"\n", 1)
            self._cmd(linea.decode().strip().upper())
        return len(data)

    def close(self):
        pass

    # ---------- interno ----------
    def _send(self, texto):
        with self._lock:
            self._out += (texto + "\n").encode()

    def _senal(self, ch, t):
        if ch == 0:
            return 2048 + 1500 * math.sin(2 * math.pi * 0.2 * t) + np.random.normal(0, 8)
        if ch == 1:
            return 1200 + 300 * math.sin(2 * math.pi * 0.05 * t) + np.random.normal(0, 15)
        f, d = self.pwm[0]
        return 3500 if (t * f) % 1.0 < d / 1000 else 100

    def _tick(self):
        if self.stream is None:
            return
        ch, ms, prox = self.stream
        ahora = time.monotonic()
        while ahora >= prox:
            t = prox - self.t0
            if ch == "ALL":
                r = [int(np.clip(self._senal(i, t), 0, 4095)) for i in range(3)]
                self._send(f"ADC ALL {r[0]} {r[1]} {r[2]}")
            else:
                r = int(np.clip(self._senal(int(ch), t), 0, 4095))
                self._send(f"ADC {ch} {r} {r * 3.3 / 4095:.3f}")
            prox += ms / 1000
        self.stream = (ch, ms, prox)

    def _cmd(self, c):
        p = c.split()
        if not p:
            return
        try:
            getattr(self, "_c_" + p[0].lower(), self._c_unknown)(p)
        except (ValueError, IndexError):
            self._send("ERR ARGS")

    def _c_unknown(self, p):
        self._send("ERR UNKNOWN_CMD")

    def _c_ping(self, p):
        self._send("OK PONG")

    def _c_ver(self, p):
        self._send("OK ESTACION_ADQ SIM")

    def _c_out(self, p):
        if p[1] == "GET":
            self._send(f"OK 1 {'ON' if self.out[0] else 'OFF'} 2 {'ON' if self.out[1] else 'OFF'}")
            return
        n = int(p[1])
        if n not in (1, 2):
            self._send("ERR CHANNEL")
            return
        a = p[2]
        if a == "ON":
            self.out[n - 1] = True
        elif a == "OFF":
            self.out[n - 1] = False
        elif a == "TOGGLE":
            self.out[n - 1] = not self.out[n - 1]
        elif a == "BLINK":
            self._send(f"OK {n} BLINK")
            return
        elif a != "GET":
            self._send("ERR ARGS")
            return
        self._send(f"OK {n} {'ON' if self.out[n - 1] else 'OFF'}")

    def _c_pwm(self, p):
        if p[1] == "MEAS":
            f, d = self.pwm[0]
            if d in (0, 1000):
                self._send(f"OK MEAS NOSIGNAL {'HIGH' if d else 'LOW'}")
            else:
                self._send(f"OK MEAS FREQ {f:.1f} DUTY {d / 10:.1f}")
            return
        ch = int(p[1])
        if ch not in (1, 2):
            self._send("ERR CHANNEL")
            return
        i = 2
        while i < len(p) and p[i] != "GET":
            if p[i] == "FREQ":
                f = int(p[i + 1])
                if not 1 <= f <= 100000:
                    self._send("ERR RANGE")
                    return
                self.pwm[ch - 1][0] = f
            elif p[i] == "DUTY":
                d = float(p[i + 1])
                if not 0 <= d <= 100:
                    self._send("ERR RANGE")
                    return
                self.pwm[ch - 1][1] = int(round(d * 10))
            i += 2
        f, d = self.pwm[ch - 1]
        self._send(f"OK {ch} FREQ {f:.1f} DUTY {d / 10:.1f}")

    def _c_servo(self, p):
        if p[1] == "GET":
            self._send(f"OK SERVO {self.servo} {self.servo}")
            return
        a = int(p[1])
        if not 0 <= a <= 180:
            self._send("ERR RANGE")
            return
        self.servo = a
        self.pwm[1] = [50, int(round((1000 + a * 1000 / 180) / 20))]   # pulso 1..2 ms en 20 ms, por mil
        self._send(f"OK SERVO {a}")

    def _c_i2c(self, p):
        bus = int(p[2]) if len(p) > 2 else 1
        self._send("OK 0x20 0x21" if bus == 1 else "OK 0x3C")

    def _c_pcf(self, p):
        a = int(p[2], 0)
        if a not in self.pcf:
            self._send("ERR I2C_NACK")
            return
        if p[1] == "WR":
            self.pcf[a] = int(p[3], 0) & 0xFF
            self._send(f"OK 0x{a:02X} 0x{self.pcf[a]:02X}")
        else:
            v = self.pcf[a]
            if a == 0x21 and (time.monotonic() % 3) < 0.5:
                v &= 0xFE                        # simula un pulsador en P0
            self._send(f"OK 0x{a:02X} 0x{v:02X}")

    def _c_seq(self, p):
        if p[1] == "STOP":
            self.seq[2] = False
            self._send("OK SEQ STOP")
        elif p[1] == "GET":
            self._send(f"OK SEQ {self.seq[0]} {self.seq[1]} {'RUN' if self.seq[2] else 'STOP'}")
        else:
            self.seq = [int(p[1]), int(p[2]) if len(p) > 2 else self.seq[1], True]
            self._send(f"OK SEQ {self.seq[0]} {self.seq[1]}")

    def _c_adc(self, p):
        s = p[1]
        if s == "RD":
            t = time.monotonic() - self.t0
            if p[2] == "ALL":
                r = [int(np.clip(self._senal(i, t), 0, 4095)) for i in range(3)]
                self._send(f"OK {r[0]} {r[1]} {r[2]}")
            else:
                r = int(np.clip(self._senal(int(p[2]), t), 0, 4095))
                self._send(f"OK {r} {r * 3.3 / 4095:.3f}")
        elif s == "STREAM":
            ms = int(p[3])
            if not 10 <= ms <= 5000:
                self._send("ERR RANGE")
                return
            self._send(f"OK STREAM {p[2]} {ms}")
            self.stream = (p[2], ms, time.monotonic())
        elif s == "STOP":
            self.stream = None
            self._send("OK STOP")
        elif s == "FS":
            self._send("OK FS 1000.00 1000.00 0")
        elif s == "BLOCK":
            ch, n, fs = int(p[2]), int(p[3]), int(p[4])
            if n & (n - 1) or not 64 <= n <= 2048 or not 100 <= fs <= 20000:
                self._send("ERR RANGE")
                return
            arr = round(1e6 / fs) - 1
            fs_real = 1e6 / (arr + 1)
            t = np.arange(n) / fs_real + (time.monotonic() - self.t0)
            v = [int(np.clip(self._senal(ch, ti), 0, 4095)) for ti in t]
            self._send(f"OK BLOCK {n} {fs}")
            self._send(f"DATA {n} {fs_real:.2f} " + " ".join(map(str, v)))
        else:
            self._send("ERR ARGS")
