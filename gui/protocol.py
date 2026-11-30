"""
protocol.py
Lógica del protocolo: envía comandos, empareja cada respuesta con su
comando y separa los mensajes que llegan sin pedirlos (stream del ADC).

Reglas del firmware que se aprovechan aquí:
  - Cada comando recibe exactamente una línea de respuesta: "OK ..." o "ERR ...".
    La excepción es ADC BLOCK, cuya respuesta es la línea "DATA ...".
  - Las respuestas llegan en el mismo orden en que se enviaron los comandos.
    Por eso alcanza con una cola FIFO de comandos pendientes.
  - Las líneas "ADC <ch> ..." y "ADC ALL ..." son del stream y no responden a nada.
"""
import time
from collections import deque


def respuesta_esperada(cmd, line):
    """True si 'line' tiene la forma de respuesta que corresponde a 'cmd'.

    Sirve para detectar respuestas tardías: si un comando se dio por perdido
    (timeout) y su respuesta llega después, no debe asignarse al comando
    siguiente de la cola. Un ERR siempre se acepta.
    """
    if line.startswith("ERR"):
        return True
    c = cmd.upper().split()
    p = line.split()
    if len(p) < 2:
        return False
    op = c[0]
    if op == "PING":
        return p[1] == "PONG"
    if op == "VER":
        return p[1].startswith("ESTACION")
    if op == "PCF":
        return len(p) == 3 and p[1].startswith("0x")
    if op == "I2C":
        return p[1] == "NONE" or p[1].startswith("0x")
    if op == "OUT":
        return p[1] in ("1", "2")
    if op == "PWM" and len(c) > 1:
        return p[1] == "MEAS" if c[1] == "MEAS" else p[1] == c[1]
    if op in ("SERVO", "SEQ"):
        return p[1] == op
    if op == "ADC" and len(c) > 1:
        sub = c[1]
        if sub == "RD":
            return p[1].isdigit()
        return p[1] == sub          # STREAM, STOP, FS
    return True


class Pending:
    def __init__(self, cmd, callback, timeout, quiet=False):
        self.quiet = quiet
        self.cmd = cmd
        self.callback = callback
        self.sent = time.monotonic()
        self.timeout = timeout


class Protocol:
    def __init__(self, link, on_log, on_stream, on_data, on_event):
        self.link = link
        self.on_log = on_log          # (dirección, texto)
        self.on_stream = on_stream    # (lista de str) partes de la línea ADC
        self.on_data = on_data        # (n, fs, valores crudos)
        self.on_event = on_event      # (texto) evento para diagnóstico
        self.pending = deque()
        self.stats = dict(enviados=0, ok=0, err=0, timeouts=0, stream=0, bloques=0)
        self.last_error = ""

    def reset(self):
        self.pending.clear()

    def send(self, cmd, callback=None, timeout=1.5, quiet=False):
        """Envía un comando. callback(ok: bool, respuesta: str) se llama al llegar
        la respuesta o al vencer el tiempo de espera."""
        if not self.link.is_open:
            if callback:
                callback(False, "ERR NOT_CONNECTED")
            return False
        try:
            self.link.write_line(cmd)
        except Exception as e:
            self.on_event(f"Error al escribir: {e}")
            if callback:
                callback(False, f"ERR WRITE {e}")
            return False
        if cmd.upper().startswith("I2C SCAN"):
            timeout = max(timeout, 4.0)      # un bus con problemas puede tardar más en responder
        self.pending.append(Pending(cmd, callback, timeout, quiet))
        self.stats["enviados"] += 1
        if not quiet:
            self.on_log(">>", cmd)
        return True

    def handle_line(self, line):
        if line.startswith("ADC "):
            self.stats["stream"] += 1
            self.on_log("<<s", line)
            self.on_stream(line.split())
            return

        if line.startswith("DATA "):
            self.stats["bloques"] += 1
            partes = line.split()
            self.on_log("<<", f"DATA {partes[1]} {partes[2]} ... ({len(partes) - 3} valores)")
            try:
                n, fs = int(partes[1]), float(partes[2])
                valores = [int(v) for v in partes[3:]]
            except (ValueError, IndexError):
                self.on_event("Línea DATA mal formada")
                return
            if self.pending and self.pending[0].cmd.upper().startswith("ADC BLOCK"):
                p = self.pending.popleft()
                if p.callback:
                    p.callback(True, "DATA")
            self.on_data(n, fs, valores)
            return

        if line.startswith("OK") or line.startswith("ERR"):
            if not (self.pending and self.pending[0].quiet):
                self.on_log("<<", line)
            ok = line.startswith("OK")
            self.stats["ok" if ok else "err"] += 1
            if not ok:
                self.last_error = line
                self.on_event(f"Error del equipo: {line}")
            if self.pending and not respuesta_esperada(self.pending[0].cmd, line):
                # Respuesta de un comando que ya se había dado por perdido: se descarta
                self.stats["tardias"] = self.stats.get("tardias", 0) + 1
                self.on_event(f"Respuesta tardía descartada: {line}")
                return
            if self.pending:
                p = self.pending.popleft()
                if p.callback:
                    p.callback(ok, line)
            else:
                self.on_event(f"Respuesta sin comando pendiente: {line}")
            return

        self.on_log("<<?", line)
        self.on_event(f"Línea no reconocida: {line[:60]}")

    def check_timeouts(self):
        now = time.monotonic()
        while self.pending and now - self.pending[0].sent > self.pending[0].timeout:
            p = self.pending.popleft()
            self.stats["timeouts"] += 1
            self.on_event(f"Sin respuesta a '{p.cmd}'")
            self.on_log("!!", f"timeout: {p.cmd}")
            if p.callback:
                p.callback(False, "TIMEOUT")


def parse_kv(resp, clave, tipo=float, defecto=None):
    """Busca 'CLAVE valor' dentro de una respuesta. Ej: parse_kv('OK 1 FREQ 1000.0 DUTY 50.0', 'FREQ')"""
    partes = resp.split()
    try:
        return tipo(partes[partes.index(clave) + 1])
    except (ValueError, IndexError):
        return defecto
