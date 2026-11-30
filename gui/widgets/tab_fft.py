"""
tab_fft.py
Pestaña de la FFT: pide un bloque al STM32 (ADC BLOCK), calcula el
espectro en Python y muestra la señal en el tiempo y el espectro en Hz,
con la frecuencia dominante, su amplitud, Δf y fs/2.
"""
import csv
import time
import tkinter as tk
from tkinter import filedialog, ttk

from fft_processor import VENTANAS, analizar
from widgets.common import SERIE, TEXTO_2, crear_figura, estilo_ejes


class TabFft(ttk.Frame):
    def __init__(self, parent, app):
        super().__init__(parent, padding=10)
        self.app = app
        self.res = None
        cfg = app.cfg

        c = ttk.Frame(self)
        c.pack(fill="x")
        ttk.Label(c, text="Canal:").pack(side="left")
        self.cb_ch = ttk.Combobox(c, values=["0", "1", "2"], width=3, state="readonly")
        self.cb_ch.set(str(cfg["fft_canal"]))
        self.cb_ch.pack(side="left", padx=4)
        ttk.Label(c, text="N:").pack(side="left", padx=(8, 2))
        self.cb_n = ttk.Combobox(c, values=["64", "128", "256", "512", "1024", "2048"], width=5, state="readonly")
        self.cb_n.set(str(cfg["fft_n"]))
        self.cb_n.pack(side="left")
        ttk.Label(c, text="fs (Hz, 100 a 20 000):").pack(side="left", padx=(8, 2))
        self.v_fs = tk.StringVar(value=str(cfg["fft_fs"]))
        ttk.Entry(c, textvariable=self.v_fs, width=7).pack(side="left")
        ttk.Label(c, text="Ventana:").pack(side="left", padx=(8, 2))
        self.cb_win = ttk.Combobox(c, values=list(VENTANAS), width=11, state="readonly")
        self.cb_win.set(cfg["fft_ventana"])
        self.cb_win.pack(side="left")
        self.cb_win.bind("<<ComboboxSelected>>", lambda e: self._recalcular())
        self.var_db = tk.BooleanVar(value=bool(cfg["fft_db"]))
        ttk.Checkbutton(c, text="dB", variable=self.var_db, command=self._recalcular).pack(side="left", padx=8)
        ttk.Button(c, text="Adquirir", command=self.adquirir).pack(side="left", padx=4)
        self.var_rep = tk.BooleanVar(value=False)
        ttk.Checkbutton(c, text="Repetir", variable=self.var_rep).pack(side="left")
        ttk.Button(c, text="Exportar CSV", command=self.exportar).pack(side="left", padx=4)

        self.lb_info = ttk.Label(self, text="Δf = fs/N     f Nyquist = fs/2", font=("Consolas", 10))
        self.lb_info.pack(anchor="w", pady=(6, 0))
        self.lb_pico = ttk.Label(self, text="Frecuencia dominante: ?", font=("Consolas", 11, "bold"))
        self.lb_pico.pack(anchor="w", pady=(2, 4))

        self.fig, (self.ax_t, self.ax_f), self.canvas = crear_figura(self, 2, 5.4)
        self.canvas.get_tk_widget().pack(fill="both", expand=True)
        self._ejes_vacios()
        self.esperando = False
        self.after(500, self._repetir)

    def _ejes_vacios(self):
        estilo_ejes(self.ax_t, "Señal en el tiempo", "t (ms)", "V")
        estilo_ejes(self.ax_f, "Espectro de magnitud (sin DC, con ventana)", "f (Hz)", "|V| pico")
        self.fig.tight_layout()

    def adquirir(self):
        if self.esperando:
            return
        try:
            n, fs = int(self.cb_n.get()), int(float(self.v_fs.get()))
        except ValueError:
            self.lb_pico.configure(text="fs no válida")
            return
        ch = self.cb_ch.get()
        self.app.cfg.update(fft_canal=ch, fft_n=n, fft_fs=fs, fft_ventana=self.cb_win.get(), fft_db=self.var_db.get())
        self.esperando = True
        self.lb_pico.configure(text=f"Adquiriendo {n} muestras a {fs} Hz ({n / fs * 1000:.0f} ms)...")
        self._id_bloque = getattr(self, "_id_bloque", 0) + 1
        self.app.proto.send(f"ADC BLOCK {ch} {n} {fs}", self._resp)
        # Si el bloque no llega en el tiempo de captura más un margen, se libera la espera
        mi_id = self._id_bloque
        self.after(int((3 + 2 * n / fs) * 1000), lambda: self._vencido(mi_id))

    def _resp(self, ok, r):
        if not ok:                       # OK BLOCK: aceptado, los datos llegan después
            self.esperando = False
            self.lb_pico.configure(text=f"Error: {r}")

    def _vencido(self, mi_id):
        if self.esperando and mi_id == self._id_bloque:
            self.esperando = False
            self.lb_pico.configure(text="El bloque no llegó a tiempo")
            self.app.evento("Bloque DATA no recibido a tiempo")

    def on_data(self, n, fs, valores):
        self.esperando = False
        self.raw = valores
        self.fs = fs
        self._recalcular()

    def _recalcular(self):
        if not getattr(self, "raw", None):
            return
        r = analizar(self.raw, self.fs, self.cb_win.get())
        self.res = r
        db = self.var_db.get()

        self.ax_t.clear()
        self.ax_f.clear()
        self._ejes_vacios()
        mostrar = min(r["n"], 400)
        self.ax_t.plot(r["t"][:mostrar] * 1000, r["v"][:mostrar], color=SERIE[0], linewidth=1.4)
        y = r["mag_db"] if db else r["mag"]
        self.ax_f.plot(r["f"], y, color=SERIE[0], linewidth=1.4)
        self.ax_f.axvline(r["f_pico"], color=TEXTO_2, linestyle="--", linewidth=1)
        self.ax_f.annotate(f"{r['f_pico']:.1f} Hz", xy=(r["f_pico"], y[r["k"]]), xytext=(6, -2),
                           textcoords="offset points", fontsize=9, color="#191919")
        self.ax_f.set_xlim(0, r["f_nyq"])
        if db:
            self.ax_f.set_ylabel("dBV pico", fontsize=9, color=TEXTO_2)
            self.ax_f.set_ylim(max(-100, y[1:].max() - 90), y[1:].max() + 5)
        self.fig.tight_layout()
        self.canvas.draw_idle()

        self.lb_info.configure(text=f"N = {r['n']}   fs = {r['fs']:.2f} Hz   Δf = {r['df']:.3f} Hz   "
                                    f"f Nyquist = {r['f_nyq']:.1f} Hz   DC = {r['dc']:.3f} V   Vpp = {r['vpp']:.3f} V")
        self.lb_pico.configure(text=f"Frecuencia dominante: {r['f_pico']:.2f} Hz  (±{r['df'] / 2:.2f} Hz)    "
                                    f"Amplitud: {r['amp_pico']:.3f} V pico")

    def _repetir(self):
        if self.var_rep.get() and self.app.link.is_open and not self.esperando:
            self.adquirir()
        self.after(500, self._repetir)

    def exportar(self):
        if self.res is None:
            return
        ruta = filedialog.asksaveasfilename(defaultextension=".csv", filetypes=[("CSV", "*.csv")],
                                            initialfile=time.strftime("fft_%Y%m%d_%H%M%S.csv"))
        if not ruta:
            return
        r = self.res
        with open(ruta, "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["# fs", r["fs"], "N", r["n"], "df", r["df"], "pico_Hz", r["f_pico"], "amp_V", r["amp_pico"]])
            w.writerow(["n", "t_s", "v", "f_Hz", "mag_V", "mag_dB"])
            for i in range(r["n"]):
                fila = [i, f"{r['t'][i]:.6f}", f"{r['v'][i]:.4f}"]
                if i < len(r["f"]):
                    fila += [f"{r['f'][i]:.3f}", f"{r['mag'][i]:.5f}", f"{r['mag_db'][i]:.2f}"]
                w.writerow(fila)
        self.app.evento(f"FFT exportada en {ruta}")
