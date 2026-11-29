/**
 * pwm.cpp
 */
#include "pwm.h"
#include "tim.h"

/*
 * Reloj de los timers: APB1 = 48 MHz con prescaler /2, y cuando el prescaler
 * de APB es distinto de 1 los timers reciben el doble (96 MHz). APB2 = 96 MHz
 * con prescaler /1, así que sus timers también reciben 96 MHz.
 */
static constexpr uint32_t TIM_CLK_HZ = 96000000U;

PwmChannel pwm1(&htim3, TIM_CHANNEL_1, TIM_CLK_HZ);
PwmChannel pwm2(&htim4, TIM_CHANNEL_3, TIM_CLK_HZ);

PwmChannel *pwm_get(unsigned n)
{
    switch (n) {
    case 1:  return &pwm1;
    case 2:  return &pwm2;
    default: return nullptr;
    }
}

bool PwmChannel::begin(uint32_t freqHz, uint16_t dutyPermille)
{
    duty = (dutyPermille > 1000U) ? 1000U : dutyPermille;
    if (!setFrequency(freqHz)) {
        return false;
    }
    return HAL_TIM_PWM_Start(htim, channel) == HAL_OK;
}

bool PwmChannel::setFrequency(uint32_t freqHz)
{
    if (freqHz < FREQ_MIN_HZ || freqHz > FREQ_MAX_HZ) {
        return false;
    }

    // Cuentas totales por período, por ejemplo 96 000 000 / 1000 = 96 000
    const uint32_t ticks = timClk / freqHz;

    // PSC más pequeño que deja ARR + 1 <= 65 536
    const uint32_t newPsc = (ticks - 1U) / 65536U;

    // ARR redondeado al entero más cercano
    const uint32_t div = (newPsc + 1U) * freqHz;
    const uint32_t newArr = ((timClk + div / 2U) / div) - 1U;

    psc = newPsc;
    arr = newArr;

    __HAL_TIM_SET_PRESCALER(htim, psc);
    __HAL_TIM_SET_AUTORELOAD(htim, arr);
    applyDuty();

    /*
     * PSC y ARR tienen registro de precarga: el valor nuevo solo se aplica en
     * el siguiente evento de update. Si se pasa de 1 Hz a 10 kHz habría que
     * esperar hasta 1 s. El bit UG genera ese evento ahora mismo: carga los
     * valores nuevos y reinicia el contador (se corta un solo período).
     */
    htim->Instance->EGR = TIM_EGR_UG;
    return true;
}

void PwmChannel::setDuty(uint16_t dutyPermille)
{
    duty = (dutyPermille > 1000U) ? 1000U : dutyPermille;
    applyDuty();    // el CCR también tiene precarga: cambia al terminar el período
}

void PwmChannel::applyDuty()
{
    // CCR = duty * (ARR + 1). Con 100 % CCR = ARR + 1 y la salida queda siempre en alto.
    const uint32_t ccr = (static_cast<uint32_t>(duty) * (arr + 1U)) / 1000U;
    __HAL_TIM_SET_COMPARE(htim, channel, ccr);
}

void PwmChannel::setPulseUs(uint32_t us)
{
    // Cuentas por µs = (f_tim / 1 MHz) / (PSC + 1)
    uint32_t ccr = (us * (timClk / 1000000U)) / (psc + 1U);
    if (ccr > arr + 1U) {
        ccr = arr + 1U;
    }
    __HAL_TIM_SET_COMPARE(htim, channel, ccr);
    duty = static_cast<uint16_t>((ccr * 1000U) / (arr + 1U));
}

uint32_t PwmChannel::freqX10() const
{
    // 96 000 000 * 10 = 960 000 000, cabe en 32 bits
    const uint32_t div = (psc + 1U) * (arr + 1U);
    return (timClk * 10U + div / 2U) / div;
}
