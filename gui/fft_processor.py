"""
fft_processor.py
FFT de un bloque de muestras del ADC.

Pasos (los que pide la guía):
  1. Convertir a voltios.
  2. Quitar la componente DC (restar el promedio). Si no se quita, el bin 0
     queda enorme y la ventana la "derrama" sobre los bins vecinos.
  3. Aplicar una ventana (Hann o Hamming) para reducir la fuga espectral:
     el bloque casi nunca contiene un número entero de períodos, y los
     bordes cortados generan componentes falsas.
  4. FFT real (rfft): N muestras -> N/2 + 1 bins, de 0 a fs/2.
  5. Magnitud en voltios de pico: |X| * 2 / suma(ventana).
     El 2 es porque el espectro de un solo lado reúne la mitad positiva y la
     negativa; dividir por la suma de la ventana corrige su ganancia.
  6. Eje en Hz: bin k -> k * fs / N.  Resolución Δf = fs/N.  Máximo fs/2.
"""
import numpy as np

from adc_manager import raw_to_v

VENTANAS = {
    "Hann": np.hanning,
    "Hamming": np.hamming,
    "Rectangular": np.ones,
}


def analizar(valores_raw, fs, ventana="Hann"):
    v = raw_to_v(np.asarray(valores_raw, dtype=float))
    n = len(v)
    x = v - v.mean()
    w = VENTANAS.get(ventana, np.hanning)(n)
    X = np.fft.rfft(x * w)
    mag = np.abs(X) * 2.0 / np.sum(w)
    mag[0] = 0.0                                   # después de quitar DC no se considera el bin 0
    f = np.fft.rfftfreq(n, d=1.0 / fs)
    k = int(np.argmax(mag[1:]) + 1)
    with np.errstate(divide="ignore"):
        mag_db = 20 * np.log10(np.maximum(mag, 1e-9))
    return dict(
        t=np.arange(n) / fs, v=v, f=f, mag=mag, mag_db=mag_db,
        k=k, f_pico=float(f[k]), amp_pico=float(mag[k]),
        df=fs / n, f_nyq=fs / 2.0, n=n, fs=fs,
        dc=float(v.mean()), vpp=float(v.max() - v.min()),
    )
