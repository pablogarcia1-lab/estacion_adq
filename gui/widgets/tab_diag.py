"""
tab_diag.py
Pestaña de diagnóstico: estado de la comunicación, contadores, último
error, latencia del PING, frecuencia de muestreo programada y medida,
registro de eventos y guardado de la configuración.
"""
import time
import tkinter as tk
from tkinter import ttk
from tkinter.scrolledtext import ScrolledText

import config_store


class TabDiag(ttk.Frame):
    def __init__(self, parent, app):
        super().__init__(parent, padding=10)
        self.app = app

        top = ttk.Frame(self)
        top.pack(fill="x")

        c = ttk.LabelFrame(top, text="Comunicación", padding=8)
        c.pack(side="left", fill="both", expand=True)
        self.lb_com = ttk.Label(c, text="", font=("Consolas", 10), justify="left")
        self.lb_com.pack(anchor="w")
        ttk.Button(c, text="Medir latencia (PING)", command=self.ping).pack(anchor="w", pady=(6, 0))
        self.lb_ping = ttk.Label(c, text="")
        self.lb_ping.pack(anchor="w")

        a = ttk.LabelFrame(top, text="Adquisición", padding=8)
        a.pack(side="left", fill="both", expand=True, padx=8)
        ttk.Button(a, text="Consultar fs (ADC FS)", command=self.fs).pack(anchor="w")
        self.lb_fs = ttk.Label(a, text="fs programada: ?\nfs medida (DWT): ?\nerrores del ADC: ?", justify="left",
                               font=("Consolas", 10))
        self.lb_fs.pack(anchor="w", pady=(4, 0))

        g = ttk.LabelFrame(top, text="Configuración", padding=8)
        g.pack(side="left", fill="both", expand=True)
        ttk.Button(g, text="Guardar configuración", command=self.guardar).pack(anchor="w")
        ttk.Button(g, text="Aplicar configuración guardada al equipo", command=self.app.aplicar_config).pack(anchor="w", pady=4)
        self.lb_cfg = ttk.Label(g, text=f"Archivo: {config_store.RUTA}", foreground="#666666", wraplength=260)
        self.lb_cfg.pack(anchor="w")

        ttk.Label(self, text="Eventos").pack(anchor="w", pady=(10, 2))
        self.ev = ScrolledText(self, height=16, font=("Consolas", 10), state="disabled")
        self.ev.pack(fill="both", expand=True)
        self.after(500, self._refrescar)

    def evento(self, texto):
        self.ev.configure(state="normal")
        self.ev.insert("end", f"{time.strftime('%H:%M:%S')}  {texto}\n")
        self.ev.see("end")
        self.ev.configure(state="disabled")

    def ping(self):
        t0 = time.perf_counter()
        self.app.proto.send("PING", lambda ok, r: self.lb_ping.configure(
            text=f"{r}  en {(time.perf_counter() - t0) * 1000:.1f} ms (ida y vuelta, incluye la espera de la interfaz)"))

    def fs(self):
        def resp(ok, r):
            if ok:
                p = r.split()   # OK FS 1000.00 1000.00 0
                med = "midiendo..." if float(p[3]) == 0 else f"{p[3]} Hz"
                self.lb_fs.configure(text=f"fs programada: {p[2]} Hz\nfs medida (DWT): {med}\nerrores del ADC: {p[4]}")
            else:
                self.lb_fs.configure(text=r)
        self.app.proto.send("ADC FS", resp)

    def guardar(self):
        config_store.guardar(self.app.cfg)
        self.evento("Configuración guardada")

    def _refrescar(self):
        s = self.app.proto.stats
        l = self.app.link
        estado = "conectado a " + l.port if l.is_open else "desconectado"
        self.lb_com.configure(text=(
            f"Estado: {estado}\n"
            f"Comandos enviados: {s['enviados']}   pendientes: {len(self.app.proto.pending)}\n"
            f"Respuestas OK: {s['ok']}   ERR: {s['err']}   sin respuesta: {s['timeouts']}   "
            f"tardías: {s.get('tardias', 0)}\n"
            f"Líneas de stream: {s['stream']}   bloques DATA: {s['bloques']}\n"
            f"Bytes recibidos: {l.bytes_rx}   enviados: {l.bytes_tx}\n"
            f"Último error: {self.app.proto.last_error or '-'}"))
        self.after(500, self._refrescar)
