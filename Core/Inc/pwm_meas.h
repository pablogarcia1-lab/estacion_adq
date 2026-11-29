/**
 * pwm_meas.h
 * Medición de frecuencia y ciclo de trabajo con TIM1 en modo PWM Input (PA8).
 *
 * Con PSC = 95 el contador avanza 1 µs por cuenta.
 *  - Flanco de subida: CCR1 guarda el contador (= período en µs - 1) y el modo
 *    esclavo Reset lo pone en 0.
 *  - Flanco de bajada: CCR2 guarda el contador (= tiempo en alto en µs - 1).
 *  - Si el contador llega a 65 535 sin flancos (65,5 ms) no hay señal: la
 *    salida está fija en 0 % o 100 %, o la frecuencia es menor que ~16 Hz.
 *
 * Para no cargar al procesador a frecuencias altas, la interrupción de
 * captura se habilita cada 100 ms, se toma un período y se vuelve a
 * deshabilitar.
 */
#ifndef PWM_MEAS_H
#define PWM_MEAS_H

#include "main.h"

struct PwmReading {
    bool     signal;      // true si hay una medición válida
    bool     levelHigh;   // sin señal: nivel fijo del pin
    uint32_t periodUs;
    uint32_t highUs;
};

class PwmMeter {
public:
    explicit PwmMeter(TIM_HandleTypeDef *htim) : htim(htim) {}

    void begin();
    void poll();
    PwmReading read() const;

    // Llamadas desde los callbacks de HAL (interrupción)
    void onCaptureIsr();
    void onOverflowIsr();

private:
    TIM_HandleTypeDef *htim;
    volatile uint32_t periodUs = 0;
    volatile uint32_t highUs   = 0;
    volatile bool     hasSignal = false;
    volatile bool     overflowed = true;   // el primer flanco no es un período completo
    uint32_t          lastArm = 0;
};

extern PwmMeter pwmMeter;

#endif /* PWM_MEAS_H */
