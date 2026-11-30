"""
common.py
Piezas compartidas por las pestañas: colores, estilo de las gráficas e
indicador tipo LED.
"""
import tkinter as tk

from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg
from matplotlib.figure import Figure

# Colores de serie en orden fijo (paleta validada para daltonismo)
SERIE = ["#257de0", "#f47230", "#00b894"]
TEXTO = "#191919"
TEXTO_2 = "#666666"
REJILLA = "#e6e6e6"
OK_VERDE = "#008a17"
ERR_ROJO = "#ec4647"
APAGADO = "#c8c8c8"


def estilo_ejes(ax, titulo="", xlabel="", ylabel=""):
    ax.set_title(titulo, fontsize=10, color=TEXTO, loc="left")
    ax.set_xlabel(xlabel, fontsize=9, color=TEXTO_2)
    ax.set_ylabel(ylabel, fontsize=9, color=TEXTO_2)
    ax.grid(True, color=REJILLA, linewidth=0.8)
    ax.tick_params(colors=TEXTO_2, labelsize=8)
    for lado in ("top", "right"):
        ax.spines[lado].set_visible(False)
    for lado in ("left", "bottom"):
        ax.spines[lado].set_color(REJILLA)


def crear_figura(parent, filas=1, alto=4.0):
    fig = Figure(figsize=(7, alto), dpi=100, facecolor="white")
    axes = [fig.add_subplot(filas, 1, i + 1) for i in range(filas)]
    canvas = FigureCanvasTkAgg(fig, master=parent)
    return fig, axes, canvas


class Led(tk.Canvas):
    """Círculo de color que indica un estado. El texto de al lado siempre dice
    el estado en palabras, para no depender solo del color."""

    def __init__(self, parent, d=16):
        super().__init__(parent, width=d, height=d, highlightthickness=0)
        try:
            self.configure(bg=parent.winfo_toplevel().cget("bg"))
        except tk.TclError:
            pass
        self._o = self.create_oval(2, 2, d - 2, d - 2, fill=APAGADO, outline="#999999")

    def set(self, color):
        self.itemconfigure(self._o, fill=color)
