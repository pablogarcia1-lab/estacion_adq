"""
tab_conexion.py
Pestaña 1: selección de puerto, conectar/desconectar, estado, registro de
comandos y respuestas, y una línea para escribir comandos a mano.
"""
import time
import tkinter as tk
from tkinter import ttk
from tkinter.scrolledtext import ScrolledText

from serial_manager import SerialManager
from widgets.common import Led, OK_VERDE, ERR_ROJO, APAGADO


class TabConexion(ttk.Frame):
    MAX_LINEAS_LOG = 2000

    def __init__(self, parent, app):
        super().__init__(parent, padding=10)
        self.app = app

        fila = ttk.Frame(self)
        fila.pack(fill="x")
        ttk.Label(fila, text="Puerto:").pack(side="left")
        self.cb_puerto = ttk.Combobox(fila, width=34, state="readonly")
        self.cb_puerto.pack(side="left", padx=5)
        ttk.Button(fila, text="Actualizar", command=self.refrescar_puertos).pack(side="left")
        self.bt_conectar = ttk.Button(fila, text="Conectar", command=self.app.toggle_conexion)
        self.bt_conectar.pack(side="left", padx=10)
        self.led = Led(fila)
        self.led.pack(side="left", padx=(10, 4))
        self.lb_estado = ttk.Label(fila, text="Desconectado")
        self.lb_estado.pack(side="left")
        self.lb_version = ttk.Label(fila, text="", foreground="#666666")
        self.lb_version.pack(side="left", padx=10)

        ttk.Label(self, text="Velocidad: no aplica. En USB CDC los datos viajan a la velocidad del USB; "
                             "los baudios que pide el puerto se ignoran.", foreground="#666666").pack(anchor="w", pady=(4, 8))

        man = ttk.Frame(self)
        man.pack(fill="x")
        ttk.Label(man, text="Comando manual:").pack(side="left")
        self.en_cmd = ttk.Entry(man, width=40)
        self.en_cmd.pack(side="left", padx=5)
        self.en_cmd.bind("<Return>", lambda e: self.enviar_manual())
        ttk.Button(man, text="Enviar", command=self.enviar_manual).pack(side="left")
        self.var_stream = tk.BooleanVar(value=False)
        ttk.Checkbutton(man, text="Mostrar líneas del stream", variable=self.var_stream).pack(side="left", padx=15)
        ttk.Button(man, text="Limpiar registro", command=self.limpiar).pack(side="right")

        self.log = ScrolledText(self, height=24, font=("Consolas", 10), state="disabled")
        self.log.pack(fill="both", expand=True, pady=(8, 0))
        self.log.tag_configure(">>", foreground="#257de0")
        self.log.tag_configure("<<", foreground="#191919")
        self.log.tag_configure("err", foreground=ERR_ROJO)
        self.log.tag_configure("!!", foreground=ERR_ROJO)
        self.log.tag_configure("<<s", foreground="#999999")
        self.log.tag_configure("<<?", foreground="#f47230")

        self.refrescar_puertos()

    def refrescar_puertos(self):
        self.puertos = SerialManager.list_ports()
        self.cb_puerto["values"] = [f"{d}  -  {desc}" for d, desc in self.puertos]
        previo = self.app.cfg.get("puerto", "")
        idx = next((i for i, (d, _) in enumerate(self.puertos) if d == previo), 0)
        if self.puertos:
            self.cb_puerto.current(idx)

    def puerto_elegido(self):
        i = self.cb_puerto.current()
        return self.puertos[i][0] if i >= 0 else ""

    def set_estado(self, conectado, texto):
        self.led.set(OK_VERDE if conectado else (ERR_ROJO if "Error" in texto or "Sin" in texto else APAGADO))
        self.lb_estado.configure(text=texto)
        self.bt_conectar.configure(text="Desconectar" if conectado else "Conectar")
        self.cb_puerto.configure(state="disabled" if conectado else "readonly")

    def enviar_manual(self):
        cmd = self.en_cmd.get().strip()
        if cmd:
            self.app.proto.send(cmd, timeout=5)
            self.en_cmd.delete(0, "end")

    def agregar(self, direccion, texto):
        if direccion == "<<s" and not self.var_stream.get():
            return
        tag = "err" if texto.startswith("ERR") else direccion
        self.log.configure(state="normal")
        self.log.insert("end", f"{time.strftime('%H:%M:%S')} {direccion[:2]} {texto}\n", tag)
        lineas = int(self.log.index("end-1c").split(".")[0])
        if lineas > self.MAX_LINEAS_LOG:
            self.log.delete("1.0", f"{lineas - self.MAX_LINEAS_LOG}.0")
        self.log.see("end")
        self.log.configure(state="disabled")

    def limpiar(self):
        self.log.configure(state="normal")
        self.log.delete("1.0", "end")
        self.log.configure(state="disabled")
