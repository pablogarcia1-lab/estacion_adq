/**
 * pwm.h
 * Generación de PWM con un temporizador del STM32.
 *
 *   f_pwm = f_tim / ((PSC + 1) * (ARR + 1))
 *   duty  = CCR / (ARR + 1)
 *
 * Para cada frecuencia se elige el PSC más pequeño que deje ARR dentro de
 * 16 bits. Así ARR queda lo más grande posible y el ciclo de trabajo tiene
 * la mejor resolución.
 *
 * El ciclo de trabajo se guarda en "por mil" (0..1000 = 0..100,0 %) para
 * trabajar con enteros y aun así tener un decimal.
 */
#ifndef PWM_H
#define PWM_H

#include "main.h"

class PwmChannel {
public:
    static constexpr uint32_t FREQ_MIN_HZ = 1;
    static constexpr uint32_t FREQ_MAX_HZ = 100000;

    PwmChannel(TIM_HandleTypeDef *htim, uint32_t channel, uint32_t timClkHz)
        : htim(htim), channel(channel), timClk(timClkHz) {}

    bool begin(uint32_t freqHz, uint16_t dutyPermille);
    bool setFrequency(uint32_t freqHz);        // false si está fuera de rango
    void setDuty(uint16_t dutyPermille);       // 0..1000
    void setPulseUs(uint32_t us);              // ancho de pulso en µs (servo)

    uint32_t freqX10() const;                  // frecuencia real x10 (999.8 Hz -> 9998)
    uint16_t dutyPermille() const { return duty; }
    uint32_t prescaler() const { return psc; }
    uint32_t autoReload() const { return arr; }

private:
    void applyDuty();

    TIM_HandleTypeDef *htim;
    uint32_t channel;
    uint32_t timClk;
    uint32_t psc  = 0;
    uint32_t arr  = 0;
    uint16_t duty = 0;
};

extern PwmChannel pwm1;   // TIM3_CH1, PA6: frecuencia y ciclo libres
extern PwmChannel pwm2;   // TIM4_CH3, PB8: servo o PWM genérico

PwmChannel *pwm_get(unsigned n);

#endif /* PWM_H */
