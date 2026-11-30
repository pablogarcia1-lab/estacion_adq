"""
serial_manager.py
Capa de comunicación serial: abre y cierra el puerto, y lee en un hilo
aparte para que la interfaz nunca se congele.

El hilo lector solo hace una cosa: junta bytes hasta cada '\n' y pone la
línea completa en una cola (queue.Queue). La interfaz saca las líneas de
esa cola desde su propio hilo, cada pocos milisegundos. Tkinter no se puede
tocar desde otro hilo, así que la cola es el único punto de contacto.
"""
import queue
import threading
import time

import serial
import serial.tools.list_ports

SIM_PORT = "SIM (simulador)"


class SerialManager:
    def __init__(self):
        self.ser = None
        self.rx = queue.Queue()          # ('line', texto) | ('error', mensaje)
        self._stop = threading.Event()
        self._thread = None
        self._lock = threading.Lock()    # una sola escritura a la vez
        self.port = ""
        self.bytes_rx = 0
        self.bytes_tx = 0

    @staticmethod
    def list_ports():
        """Lista de (puerto, descripción). Incluye el simulador para probar sin placa."""
        puertos = [(p.device, p.description) for p in serial.tools.list_ports.comports()]
        puertos.append((SIM_PORT, "Dispositivo simulado"))
        return puertos

    @property
    def is_open(self):
        return self.ser is not None

    def connect(self, port, baud=115200):
        """En USB CDC la velocidad no importa (los datos van a la velocidad del USB),
        pero pyserial pide un valor y el firmware lo guarda en SET_LINE_CODING."""
        self.disconnect()
        if port == SIM_PORT:
            from sim_device import SimSerial
            self.ser = SimSerial()
        else:
            self.ser = serial.Serial(port, baud, timeout=0.05, write_timeout=0.5)
        self.port = port
        self.bytes_rx = self.bytes_tx = 0
        self._stop.clear()
        self._thread = threading.Thread(target=self._reader, daemon=True)
        self._thread.start()

    def disconnect(self):
        self._stop.set()
        if self._thread is not None:
            self._thread.join(timeout=1)
        self._thread = None
        if self.ser is not None:
            try:
                self.ser.close()
            except Exception:
                pass
        self.ser = None

    def write_line(self, text):
        if self.ser is None:
            raise IOError("puerto cerrado")
        data = (text + "\n").encode("ascii", errors="replace")
        with self._lock:
            self.ser.write(data)
        self.bytes_tx += len(data)

    def _reader(self):
        buf = bytearray()
        while not self._stop.is_set():
            try:
                n = self.ser.in_waiting
                chunk = self.ser.read(n if n else 1)
            except (serial.SerialException, OSError) as e:
                # Típico al desconectar el cable: se avisa a la interfaz y el hilo termina
                self.rx.put(("error", str(e)))
                return
            if not chunk:
                continue
            self.bytes_rx += len(chunk)
            buf.extend(chunk)
            while True:
                i = buf.find(b"\n")
                if i < 0:
                    break
                linea = buf[:i].decode("ascii", errors="replace").strip("\r ")
                del buf[: i + 1]
                if linea:
                    self.rx.put(("line", linea))
            if len(buf) > 200000:       # protección: una "línea" sin fin no puede crecer sin límite
                buf.clear()
            time.sleep(0)
