"""
config_store.py
Guarda y carga la configuración de la interfaz en gui/config.json
(último puerto, parámetros del PWM, del stream y de la FFT).
"""
import json
import os

RUTA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "config.json")

DEFECTO = {
    "puerto": "",
    "pwm1_freq": 1000, "pwm1_duty": 50.0,
    "pwm2_freq": 50, "pwm2_duty": 7.5,
    "servo": 90,
    "adc_canal": "0", "adc_periodo_ms": 50, "adc_ventana_s": 10,
    "fft_canal": 2, "fft_n": 1024, "fft_fs": 10000, "fft_ventana": "Hann", "fft_db": False,
    "seq_n": 1, "seq_ms": 200,
    "pcf_a": "0x20", "pcf_b": "0x21",
}


def cargar(ruta=RUTA):
    cfg = dict(DEFECTO)
    try:
        with open(ruta, encoding="utf-8") as f:
            cfg.update(json.load(f))
    except (OSError, ValueError):
        pass
    return cfg


def guardar(cfg, ruta=RUTA):
    with open(ruta, "w", encoding="utf-8") as f:
        json.dump(cfg, f, indent=2, ensure_ascii=False)
