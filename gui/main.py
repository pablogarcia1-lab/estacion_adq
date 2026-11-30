"""
main.py
Punto de entrada de la interfaz gráfica.
Uso:  python gui/main.py
"""
import os
import sys
import tkinter as tk

# Permite ejecutar desde cualquier carpeta: los módulos están junto a este archivo
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from gui import App  # noqa: E402


def main():
    root = tk.Tk()
    App(root)
    root.mainloop()
    try:
        root.destroy()
    except tk.TclError:
        pass


if __name__ == "__main__":
    main()
