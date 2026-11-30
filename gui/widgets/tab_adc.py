"""
tab_adc.py
Pestaña del ADC: lectura instantánea, stream continuo con gráfica de
voltaje contra tiempo, estadísticas y exportación a CSV.
"""
import time
import tkinter as tk
from tkinter import filedialog, ttk

from adc_manager import AdcManager
from widgets.common import SERIE, crear_figura, estilo_ejes


class TabAdc(ttk.Frame):
    def __init__(self, parent, app):
        super().__init__(parent, padding=10)
        self.app = app
        self.data = AdcManager()
        cfg = app.cfg

        # ---------- lectura instantánea ----------
        r = ttk.LabelFrame(self, text="Lectura instantánea", padding=8)
        r.pack(fill="x")
        self.lb_rd = []
        for ch in range(3):
            ttk.Button(r, text=f"Leer CH{ch}", command=lambda ch=ch: self.leer(ch)).grid(row=0, column=2 * ch, padx=4)
            lb = ttk.Label(r, text="raw ----   -.--- V", width=22, font=("Consolas", 10))
            lb.grid(row=0, column=2 * ch + 1, padx=(0, 12))
            self.lb_rd.append(lb)

        # ---------- stream ----------
        s = ttk.LabelFrame(self, text="Adquisición continua", padding=8)
        s.pack(fill="x", pady=8)
        ttk.Label(s, text="Canal:").pack(side="left")
        self.cb_ch = ttk.Combobox(s, values=["0", "1", "2", "ALL"], width=5, state="readonly")
        self.cb_ch.set(str(cfg["adc_canal"]))
        self.cb_ch.pack(side="left", padx=4)
        ttk.Label(s, text="Período (ms):").pack(side="left", padx=(10, 2))
        self.v_ms = tk.StringVar(value=str(cfg["adc_periodo_ms"]))
        ttk.Spinbox(s, from_=10, to=5000, increment=10, textvariable=self.v_ms, width=6).pack(side="left")
        self.lb_fs = ttk.Label(s, text="", foreground="#666666", width=16)
        self.lb_fs.pack(side="left", padx=4)
        self.v_ms.trace_add("write", lambda *a: self._mostrar_fs())
        self._mostrar_fs()
        ttk.Button(s, text="Iniciar", command=self.iniciar).pack(side="left", padx=4)
        ttk.Button(s, text="Detener", command=self.detener).pack(side="left")
        ttk.Button(s, text="Limpiar", command=self.limpiar).pack(side="left", padx=4)
        ttk.Button(s, text="Exportar CSV", command=self.exportar).pack(side="left", padx=4)
        ttk.Label(s, text="Ventana (s):").pack(side="left", padx=(10, 2))
        self.v_win = tk.StringVar(value=str(cfg["adc_ventana_s"]))
        ttk.Spinbox(s, from_=2, to=120, increment=1, textvariable=self.v_win, width=4).pack(side="left")

        self.lb_stats = ttk.Label(self, text="", font=("Consolas", 10))
        self.lb_stats.pack(anchor="w")

        self.fig, (self.ax,), self.canvas = crear_figura(self, 1, 4.2)
        self.canvas.get_tk_widget().pack(fill="both", expand=True)
        estilo_ejes(self.ax, "Voltaje contra tiempo", "t (s)", "V")
        self.lines = [self.ax.plot([], [], color=SERIE[i], linewidth=1.6, label=AdcManager.NOMBRES[i])[0]
                      for i in range(3)]
        self.ax.set_ylim(-0.1, 3.4)
        self.ax.legend(loc="upper right", fontsize=8, frameon=False)
        self.fig.tight_layout()
        self._ultimo_dibujo = 0
        self.after(150, self._redibujar)

    def _mostrar_fs(self):
        try:
            self.lb_fs.configure(text=f"= {1000 / float(self.v_ms.get()):.1f} muestras/s")
        except (ValueError, ZeroDivisionError):
            self.lb_fs.configure(text="")

    def leer(self, ch):
        self.app.proto.send(f"ADC RD {ch}", lambda ok, r, ch=ch: self.lb_rd[ch].configure(
            text=(f"raw {r.split()[1]:>4}   {r.split()[2]} V" if ok else r)))

    def iniciar(self):
        ch, ms = self.cb_ch.get(), self.v_ms.get()
        self.app.cfg["adc_canal"], self.app.cfg["adc_periodo_ms"] = ch, ms
        self.app.proto.send(f"ADC STREAM {ch} {ms}")

    def detener(self):
        self.app.proto.send("ADC STOP")

    def limpiar(self):
        self.data.clear()

    def exportar(self):
        ruta = filedialog.asksaveasfilename(defaultextension=".csv", filetypes=[("CSV", "*.csv")],
                                            initialfile=time.strftime("adc_%Y%m%d_%H%M%S.csv"))
        if ruta:
            n = self.data.export_csv(ruta)
            self.app.evento(f"CSV exportado: {n} muestras en {ruta}")

    def on_stream(self, partes):
        self.data.add_line(partes)

    def _redibujar(self):
        if self.data.t:
            try:
                win = float(self.v_win.get())
            except ValueError:
                win = 10.0
            t = list(self.data.t)
            t_fin = t[-1]
            i0 = next((i for i, x in enumerate(t) if x >= t_fin - win), 0)
            textos = []
            for ch in range(3):
                v = list(self.data.v[ch])[i0:]
                self.lines[ch].set_data(t[i0:], v)
                st = self.data.stats(ch)
                if st:
                    textos.append(f"CH{ch} min {st['min']:.2f} max {st['max']:.2f} prom {st['prom']:.2f} V")
            self.ax.set_xlim(max(0.0, t_fin - win), max(win, t_fin))
            self.lb_stats.configure(text="   |   ".join(textos) + f"   |   {len(t)} muestras")
            self.canvas.draw_idle()
        self.after(150, self._redibujar)
