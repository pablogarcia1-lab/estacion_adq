"""
tab_i2c.py
Pestaña de los expansores PCF8574: escaneo I2C, 8 casillas por expansor
para escribir, lectura del estado de los 8 pines y secuencias de LEDs.
"""
import tkinter as tk
from tkinter import ttk

from widgets.common import Led, OK_VERDE, APAGADO, ERR_ROJO

SECUENCIAS = ["1 Adelante", "2 Atrás", "3 Ida y vuelta", "4 Progresivo",
              "5 Extremos al centro", "6 Alternancia", "7 Todos on/off"]


class PanelPcf(ttk.LabelFrame):
    def __init__(self, parent, app, titulo, direccion, nota):
        super().__init__(parent, text=titulo, padding=10)
        self.app = app
        f = ttk.Frame(self)
        f.pack(fill="x")
        ttk.Label(f, text="Dirección:").pack(side="left")
        self.v_dir = tk.StringVar(value=direccion)
        ttk.Entry(f, textvariable=self.v_dir, width=6).pack(side="left", padx=4)
        self.led = Led(f)
        self.led.pack(side="left", padx=(10, 4))
        self.lb_estado = ttk.Label(f, text="sin verificar")
        self.lb_estado.pack(side="left")
        ttk.Label(self, text=nota, foreground="#666666").pack(anchor="w", pady=(4, 6))

        grid = ttk.Frame(self)
        grid.pack(anchor="w")
        ttk.Label(grid, text="Pin").grid(row=0, column=0, sticky="w")
        ttk.Label(grid, text="Escribir").grid(row=1, column=0, sticky="w")
        ttk.Label(grid, text="Leído").grid(row=2, column=0, sticky="w")
        self.bits = []
        self.leds = []
        for i in range(8):
            col = 8 - i                        # P7 a la izquierda, P0 a la derecha (como el byte)
            ttk.Label(grid, text=f"P{i}").grid(row=0, column=col, padx=6)
            v = tk.IntVar(value=1)
            ttk.Checkbutton(grid, variable=v, command=self._actualizar_hex).grid(row=1, column=col)
            self.bits.append(v)
            l = Led(grid, 14)
            l.grid(row=2, column=col, pady=3)
            self.leds.append(l)

        b = ttk.Frame(self)
        b.pack(fill="x", pady=(6, 0))
        self.lb_hex = ttk.Label(b, text="0xFF", width=7, font=("Consolas", 10))
        self.lb_hex.pack(side="left")
        for texto, cmd in (("Escribir", self.escribir), ("Leer", self.leer),
                           ("Todos 1", lambda: self._poner(0xFF)), ("Todos 0", lambda: self._poner(0x00))):
            ttk.Button(b, text=texto, width=8, command=cmd).pack(side="left", padx=2)
        self.var_auto = tk.BooleanVar(value=False)
        ttk.Checkbutton(self, text="Leer cada 300 ms", variable=self.var_auto).pack(anchor="w", pady=(4, 0))
        self.lb_leido = ttk.Label(self, text="Leído: ?", font=("Consolas", 10))
        self.lb_leido.pack(anchor="w", pady=(4, 0))

    def direccion(self):
        return self.v_dir.get().strip()

    def valor(self):
        return sum(v.get() << i for i, v in enumerate(self.bits))

    def _poner(self, val):
        for i, v in enumerate(self.bits):
            v.set((val >> i) & 1)
        self._actualizar_hex()

    def _actualizar_hex(self):
        self.lb_hex.configure(text=f"0x{self.valor():02X}")

    def escribir(self):
        self.app.proto.send(f"PCF WR {self.direccion()} 0x{self.valor():02X}", self._resp_wr)

    def leer(self):
        self.app.proto.send(f"PCF RD {self.direccion()}", self._resp_rd)

    def _marcar(self, ok, texto):
        self.led.set(OK_VERDE if ok else ERR_ROJO)
        self.lb_estado.configure(text=texto)

    def _resp_wr(self, ok, r):
        self._marcar(ok, "responde" if ok else r)

    def _resp_rd(self, ok, r):
        self._marcar(ok, "responde" if ok else r)
        if not ok:
            return
        try:
            val = int(r.split()[-1], 16)
        except ValueError:
            self.lb_leido.configure(text=f"Respuesta inesperada: {r}")
            return
        for i, l in enumerate(self.leds):
            l.set(OK_VERDE if (val >> i) & 1 else APAGADO)
        self.lb_leido.configure(text=f"Leído: 0x{val:02X}  =  {val:08b}  (P7 ... P0, 1 = nivel alto)")


class TabI2c(ttk.Frame):
    def __init__(self, parent, app):
        super().__init__(parent, padding=10)
        self.app = app
        cfg = app.cfg

        s = ttk.Frame(self)
        s.pack(fill="x")
        ttk.Button(s, text="Escanear bus 1 (PCF8574)", command=lambda: self.escanear(1)).pack(side="left")
        ttk.Button(s, text="Escanear bus 2 (OLED)", command=lambda: self.escanear(2)).pack(side="left", padx=6)
        self.lb_scan = ttk.Label(s, text="Dispositivos: ?", font=("Consolas", 10))
        self.lb_scan.pack(side="left", padx=10)

        cont = ttk.Frame(self)
        cont.pack(fill="x", pady=10)
        self.pa = PanelPcf(cont, app, "Expansor A: LEDs", cfg["pcf_a"],
                           "LEDs desde 3,3 V con resistencia: se encienden con 0.")
        self.pa.pack(side="left", fill="both", expand=True, padx=(0, 5))
        self.pb = PanelPcf(cont, app, "Expansor B: pulsadores", cfg["pcf_b"],
                           "Pulsadores a GND: escribir 1 y leer; presionado = 0.")
        self.pb.pack(side="left", fill="both", expand=True, padx=(5, 0))

        q = ttk.LabelFrame(self, text="Secuencias de LEDs en el expansor A (ampliación)", padding=10)
        q.pack(fill="x")
        self.cb_seq = ttk.Combobox(q, values=SECUENCIAS, state="readonly", width=22)
        self.cb_seq.current(max(0, min(6, int(cfg["seq_n"]) - 1)))
        self.cb_seq.pack(side="left")
        ttk.Label(q, text="Período (ms, 50 a 2000):").pack(side="left", padx=(10, 2))
        self.v_ms = tk.StringVar(value=str(cfg["seq_ms"]))
        ttk.Entry(q, textvariable=self.v_ms, width=7).pack(side="left")
        ttk.Button(q, text="Iniciar", command=self.seq_iniciar).pack(side="left", padx=6)
        ttk.Button(q, text="Detener", command=lambda: self.app.proto.send("SEQ STOP", self._seq_resp)).pack(side="left")
        self.lb_seq = ttk.Label(q, text="")
        self.lb_seq.pack(side="left", padx=10)
        ttk.Label(self, text="Pulsadores del expansor B: P0 iniciar/detener, P1 siguiente secuencia, "
                             "P2 más rápido, P3 más lento. El botón KEY de la placa también inicia/detiene.",
                  foreground="#666666").pack(anchor="w", pady=(6, 0))

        self.after(300, self._auto)

    def escanear(self, bus):
        def resp(ok, r, bus=bus):
            if ok:
                txt = " ".join(r.split()[1:])
            elif "I2C_BUS" in r:
                txt = "bus en 0 (sin pull-ups o nada conectado)"
            else:
                txt = r
            self.lb_scan.configure(text=f"Bus {bus}: {txt}")
        self.app.proto.send(f"I2C SCAN {bus}", resp)

    def seq_iniciar(self):
        n = self.cb_seq.current() + 1
        self.app.cfg["seq_n"] = n
        self.app.cfg["seq_ms"] = self.v_ms.get()
        self.app.proto.send(f"SEQ {n} {self.v_ms.get()}", self._seq_resp)

    def _seq_resp(self, ok, r):
        self.lb_seq.configure(text=r)

    def _auto(self):
        if self.app.link.is_open:
            for p in (self.pa, self.pb):
                if p.var_auto.get():
                    p.leer()
        self.after(300, self._auto)
