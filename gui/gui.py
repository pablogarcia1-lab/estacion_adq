"""
gui.py
Ventana principal. Une las tres capas:
  - SerialManager (serial_manager.py): puerto y hilo lector.
  - Protocol (protocol.py): comandos, respuestas y mensajes del stream.
  - Pestañas (widgets/): lo que ve el usuario.

Todo lo que toca la interfaz ocurre en el hilo de Tkinter. Cada 20 ms
_procesar() saca de la cola las líneas que dejó el hilo lector y se las
pasa al protocolo.
"""
import time
import traceback
import tkinter as tk
from tkinter import ttk

import config_store
from protocol import Protocol
from serial_manager import SerialManager
from widgets.tab_adc import TabAdc
from widgets.tab_conexion import TabConexion
from widgets.tab_diag import TabDiag
from widgets.tab_fft import TabFft
from widgets.tab_i2c import TabI2c
from widgets.tab_salidas import TabSalidas

HEARTBEAT_MS = 2000


class App:
    def __init__(self, root):
        self.root = root
        root.title("Estación de adquisición y control - STM32F411")
        root.geometry("1100x780")
        root.minsize(900, 650)
        self.cfg = config_store.cargar()

        self.link = SerialManager()
        self.proto = Protocol(self.link, self._on_log, self._on_stream, self._on_data, self.evento)

        nb = ttk.Notebook(root)
        nb.pack(fill="both", expand=True)
        self.t_con = TabConexion(nb, self)
        self.t_sal = TabSalidas(nb, self)
        self.t_i2c = TabI2c(nb, self)
        self.t_adc = TabAdc(nb, self)
        self.t_fft = TabFft(nb, self)
        self.t_diag = TabDiag(nb, self)
        for tab, nombre in ((self.t_con, "Conexión"), (self.t_sal, "GPIO y PWM"), (self.t_i2c, "Expansores I2C"),
                            (self.t_adc, "ADC"), (self.t_fft, "FFT"), (self.t_diag, "Diagnóstico")):
            nb.add(tab, text=nombre)

        self.barra = ttk.Label(root, text="Desconectado", anchor="w", relief="sunken", padding=(6, 2))
        self.barra.pack(fill="x", side="bottom")

        self._ultimo_ok = 0.0
        self._hb_pendiente = False
        root.protocol("WM_DELETE_WINDOW", self.cerrar)
        root.after(20, self._procesar)
        root.after(HEARTBEAT_MS, self._heartbeat)

    # ---------- conexión ----------
    def toggle_conexion(self):
        if self.link.is_open:
            self.desconectar("Desconectado")
            return
        puerto = self.t_con.puerto_elegido()
        try:
            self.link.connect(puerto)
        except Exception as e:
            self.t_con.set_estado(False, f"Error al abrir {puerto}")
            self.evento(f"No se pudo abrir {puerto}: {e}")
            return
        self.proto.reset()
        self.cfg["puerto"] = puerto
        self.t_con.set_estado(True, f"Conectado a {puerto}")
        self.barra.configure(text=f"Conectado a {puerto}")
        self.evento(f"Puerto {puerto} abierto")
        self.proto.send("ADC STOP")                      # por si quedó un stream de una sesión anterior
        self.proto.send("VER", self._ver_resp)
        self.t_sal.leer_todo()

    def _ver_resp(self, ok, r):
        if ok:
            self.t_con.lb_version.configure(text=r[3:])
            self._ultimo_ok = time.monotonic()
        else:
            self.t_con.set_estado(True, "Sin respuesta del equipo")
            self.evento("El puerto se abrió pero el equipo no respondió a VER")

    def desconectar(self, texto):
        if self.link.is_open:
            try:
                self.link.write_line("ADC STOP")
            except Exception:
                pass
        self.link.disconnect()
        self.proto.reset()
        self.t_con.set_estado(False, texto)
        self.barra.configure(text=texto)
        self.evento(texto)

    def _heartbeat(self):
        """Cada 2 s un PING silencioso. Si no responde, se avisa en pantalla."""
        if self.link.is_open and not self._hb_pendiente and not self.t_fft.esperando:
            self._hb_pendiente = True

            def resp(ok, r):
                self._hb_pendiente = False
                if ok:
                    self.t_con.set_estado(True, f"Conectado a {self.link.port}")
                else:
                    self.t_con.set_estado(True, "Sin respuesta del equipo")
                    self.barra.configure(text="El equipo no responde: revise el cable o reinicie la placa")

            self.proto.send("PING", resp, timeout=1.5, quiet=True)
        self.root.after(HEARTBEAT_MS, self._heartbeat)

    # ---------- bucle de la interfaz ----------
    def _procesar(self):
        try:
            for _ in range(800):                 # límite por vuelta para no congelar la ventana
                try:
                    tipo, dato = self.link.rx.get_nowait()
                except Exception:
                    break
                if tipo == "error":
                    self.desconectar("Conexión perdida: " + dato[:60])
                    break
                try:
                    self.proto.handle_line(dato)
                except Exception as e:
                    # Un error al procesar una línea no puede detener la interfaz
                    self.evento(f"Error interno con '{dato[:40]}': {e!r}")
                    traceback.print_exc()
            self.proto.check_timeouts()
        except Exception as e:
            self.evento(f"Error interno: {e!r}")
            traceback.print_exc()
        finally:
            self.root.after(20, self._procesar)   # siempre se vuelve a programar

    # ---------- enlaces del protocolo hacia las pestañas ----------
    def _on_log(self, direccion, texto):
        self.t_con.agregar(direccion, texto)

    def _on_stream(self, partes):
        self.t_adc.on_stream(partes)

    def _on_data(self, n, fs, valores):
        self.t_fft.on_data(n, fs, valores)

    def evento(self, texto):
        self.t_diag.evento(texto)

    # ---------- configuración ----------
    def aplicar_config(self):
        c = self.cfg
        self.proto.send(f"PWM 1 FREQ {c['pwm1_freq']} DUTY {c['pwm1_duty']}",
                        lambda ok, r: self.t_sal._pwm_resp(1, ok, r))
        self.proto.send(f"SERVO {c['servo']}")
        self.evento("Configuración guardada enviada al equipo")

    def cerrar(self):
        try:
            config_store.guardar(self.cfg)
        except OSError:
            pass
        self.desconectar("Cerrando")
        self.root.quit()        # termina mainloop; main.py destruye la ventana
