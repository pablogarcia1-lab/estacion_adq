"""
tab_salidas.py
Pestaña de salidas digitales (OUT1, OUT2), PWM 1, PWM 2 / servo y la
medición del PWM 1 con el TIM1.
"""
import tkinter as tk
from tkinter import ttk

from protocol import parse_kv
from widgets.common import Led, OK_VERDE, APAGADO


class TabSalidas(ttk.Frame):
    def __init__(self, parent, app):
        super().__init__(parent, padding=10)
        self.app = app
        cfg = app.cfg

        # ---------- GPIO ----------
        g = ttk.LabelFrame(self, text="Salidas digitales", padding=10)
        g.pack(fill="x")
        self.v_blink = tk.StringVar(value="500")
        fb = ttk.Frame(g)
        fb.pack(fill="x")
        ttk.Label(fb, text="TOGGLE alterna una vez. Parpadear alterna sola cada").pack(side="left")
        ttk.Entry(fb, textvariable=self.v_blink, width=6).pack(side="left", padx=4)
        ttk.Label(fb, text="ms (50 a 5000) hasta presionar ON u OFF.").pack(side="left")
        self.leds = {}
        self.lb_out = {}
        for n, desc in ((1, "OUT1  PC13 (LED de la placa)"), (2, "OUT2  PB12 (LED externo)")):
            f = ttk.Frame(g)
            f.pack(fill="x", pady=3)
            ttk.Label(f, text=desc, width=30).pack(side="left")
            for accion in ("ON", "OFF", "TOGGLE"):
                ttk.Button(f, text=accion, width=8,
                           command=lambda n=n, a=accion: self.out(n, a)).pack(side="left", padx=2)
            ttk.Button(f, text="Parpadear", width=9,
                       command=lambda n=n: self.out(n, f"BLINK {self.v_blink.get()}")).pack(side="left", padx=2)
            ttk.Button(f, text="Consultar", command=lambda n=n: self.out(n, "GET")).pack(side="left", padx=8)
            self.leds[n] = Led(f)
            self.leds[n].pack(side="left", padx=(10, 4))
            self.lb_out[n] = ttk.Label(f, text="?")
            self.lb_out[n].pack(side="left")

        # ---------- PWM ----------
        self.pwm_vars = {}
        self.pwm_lbl = {}
        for ch, desc in ((1, "PWM 1  TIM3_CH1  PA6"), (2, "PWM 2  TIM4_CH3  PB8")):
            fr = ttk.LabelFrame(self, text=desc, padding=10)
            fr.pack(fill="x", pady=(10, 0))
            vf = tk.StringVar(value=str(cfg[f"pwm{ch}_freq"]))
            vd = tk.DoubleVar(value=float(cfg[f"pwm{ch}_duty"]))
            self.pwm_vars[ch] = (vf, vd)
            ttk.Label(fr, text="Frecuencia (Hz, 1 a 100 000):").grid(row=0, column=0, sticky="w")
            e = ttk.Entry(fr, textvariable=vf, width=10)
            e.grid(row=0, column=1, sticky="w", padx=5)
            e.bind("<Return>", lambda ev, ch=ch: self.aplicar_pwm(ch))
            ttk.Label(fr, text="Ciclo de trabajo (%):").grid(row=1, column=0, sticky="w", pady=(6, 0))
            lb_d = ttk.Label(fr, text=f"{vd.get():.1f} %", width=8)
            sc = ttk.Scale(fr, from_=0, to=100, variable=vd, length=320,
                           command=lambda v, lb=lb_d: lb.configure(text=f"{float(v):.1f} %"))
            sc.grid(row=1, column=1, columnspan=2, sticky="w", padx=5, pady=(6, 0))
            sc.bind("<ButtonRelease-1>", lambda ev, ch=ch: self.aplicar_pwm(ch))
            lb_d.grid(row=1, column=3, sticky="w")
            ttk.Button(fr, text="Aplicar", command=lambda ch=ch: self.aplicar_pwm(ch)).grid(row=0, column=2, padx=5)
            ttk.Button(fr, text="Leer", command=lambda ch=ch: self.app.proto.send(
                f"PWM {ch} GET", lambda ok, r, ch=ch: self._pwm_resp(ch, ok, r))).grid(row=0, column=3, padx=5)
            self.pwm_lbl[ch] = ttk.Label(fr, text="Actual: ?", foreground="#191919")
            self.pwm_lbl[ch].grid(row=2, column=0, columnspan=4, sticky="w", pady=(6, 0))

            if ch == 1:
                ttk.Button(fr, text="Medir con TIM1", command=self.medir).grid(row=3, column=0, sticky="w", pady=(6, 0))
                self.var_auto = tk.BooleanVar(value=False)
                ttk.Checkbutton(fr, text="Medir cada segundo", variable=self.var_auto).grid(row=3, column=1, sticky="w")
                self.lb_meas = ttk.Label(fr, text="Medido: ?  (requiere el puente PA6 -> PA8)")
                self.lb_meas.grid(row=4, column=0, columnspan=4, sticky="w", pady=(4, 0))
            else:
                ttk.Label(fr, text="Servo (grados):").grid(row=3, column=0, sticky="w", pady=(8, 0))
                self.v_servo = tk.IntVar(value=int(cfg["servo"]))
                lb_s = ttk.Label(fr, text=f"{self.v_servo.get()}°", width=6)
                sc2 = ttk.Scale(fr, from_=0, to=180, length=320,
                                command=lambda v, lb=lb_s: (self.v_servo.set(int(float(v))), lb.configure(text=f"{int(float(v))}°")))
                sc2.set(self.v_servo.get())
                sc2.grid(row=3, column=1, columnspan=2, sticky="w", padx=5, pady=(8, 0))
                sc2.bind("<ButtonRelease-1>", lambda ev: self.mover_servo())
                lb_s.grid(row=3, column=3, sticky="w")
                ttk.Label(fr, text="Mover el servo devuelve el canal 2 a 50 Hz. Aplicar una frecuencia lo pasa a PWM genérico.",
                          foreground="#666666").grid(row=4, column=0, columnspan=4, sticky="w")

        self.after(1000, self._auto)

    # ---------- acciones ----------
    def out(self, n, accion):
        self.app.proto.send(f"OUT {n} {accion}", lambda ok, r, n=n: self._out_resp(n, ok, r))

    def _out_resp(self, n, ok, r):
        if not ok:
            self.lb_out[n].configure(text=r)
            return
        estado = r.split()[2]
        if estado == "BLINK":
            self.leds[n].set("#f2a600")
            self.lb_out[n].configure(text=f"Parpadeando cada {self.v_blink.get()} ms")
            return
        on = estado == "ON"
        self.leds[n].set(OK_VERDE if on else APAGADO)
        self.lb_out[n].configure(text="Encendida" if on else "Apagada")

    def leer_todo(self):
        self.app.proto.send("OUT GET", self._out_get_resp)
        for ch in (1, 2):
            self.app.proto.send(f"PWM {ch} GET", lambda ok, r, ch=ch: self._pwm_resp(ch, ok, r))

    def _out_get_resp(self, ok, r):
        if ok:
            p = r.split()      # OK 1 ON 2 OFF
            for n, est in ((1, p[2]), (2, p[4])):
                self._out_resp(n, True, f"OK {n} {est}")

    def aplicar_pwm(self, ch):
        vf, vd = self.pwm_vars[ch]
        try:
            f = int(float(vf.get()))
        except ValueError:
            self.pwm_lbl[ch].configure(text="Frecuencia no válida")
            return
        d = round(vd.get(), 1)
        self.app.cfg[f"pwm{ch}_freq"] = f
        self.app.cfg[f"pwm{ch}_duty"] = d
        self.app.proto.send(f"PWM {ch} FREQ {f} DUTY {d}", lambda ok, r, ch=ch: self._pwm_resp(ch, ok, r))

    def _pwm_resp(self, ch, ok, r):
        if not ok:
            self.pwm_lbl[ch].configure(text=f"Rechazado: {r}")
            return
        f = parse_kv(r, "FREQ")
        d = parse_kv(r, "DUTY")
        periodo = 1000.0 / f if f else 0
        self.pwm_lbl[ch].configure(text=f"Actual: {f:.1f} Hz   {d:.1f} %   (período {periodo:.3f} ms, "
                                        f"pulso {periodo * d / 100:.3f} ms)")

    def medir(self):
        self.app.proto.send("PWM MEAS", self._meas_resp)

    def _meas_resp(self, ok, r):
        if not ok:
            self.lb_meas.configure(text=f"Medido: {r}")
        elif "NOSIGNAL" in r:
            self.lb_meas.configure(text=f"Medido: sin flancos, salida fija en {r.split()[-1]}")
        else:
            self.lb_meas.configure(text=f"Medido con TIM1: {parse_kv(r, 'FREQ'):.1f} Hz   {parse_kv(r, 'DUTY'):.1f} %")

    def mover_servo(self):
        a = self.v_servo.get()
        self.app.cfg["servo"] = a
        self.app.proto.send(f"SERVO {a}")
        # El servo llega al ángulo con una rampa de ~1 s; después se lee el PWM 2 real
        self.after(1300, lambda: self.app.proto.send("PWM 2 GET", lambda ok, r: self._pwm_resp(2, ok, r)))

    def _auto(self):
        if self.var_auto.get() and self.app.link.is_open:
            self.medir()
        self.after(1000, self._auto)
