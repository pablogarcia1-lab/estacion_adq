/**
 * pwm_meas.cpp
 */
#include "pwm_meas.h"
#include "tim.h"

PwmMeter pwmMeter(&htim1);

static constexpr uint32_t REARM_MS = 100;

void PwmMeter::begin()
{
    /*
     * En modo esclavo Reset, cada flanco de subida reinicia el contador y eso
     * también genera un evento de update. Con URS = 1 solo el desbordamiento
     * genera la interrupción de update, que es la que usamos para detectar
     * que no hay señal.
     */
    htim->Instance->CR1 |= TIM_CR1_URS;

    HAL_TIM_IC_Start(htim, TIM_CHANNEL_2);       // CCR2: flanco de bajada, sin interrupción
    HAL_TIM_IC_Start_IT(htim, TIM_CHANNEL_1);    // CCR1: flanco de subida, con interrupción

    __HAL_TIM_CLEAR_FLAG(htim, TIM_FLAG_UPDATE);
    __HAL_TIM_ENABLE_IT(htim, TIM_IT_UPDATE);
    lastArm = HAL_GetTick();
}

void PwmMeter::poll()
{
    const uint32_t now = HAL_GetTick();
    if (now - lastArm < REARM_MS) {
        return;
    }
    lastArm = now;
    // Se borra la bandera vieja para esperar un período completo y nuevo
    __HAL_TIM_CLEAR_FLAG(htim, TIM_FLAG_CC1);
    __HAL_TIM_ENABLE_IT(htim, TIM_IT_CC1);
}

void PwmMeter::onCaptureIsr()
{
    // El contador va de 0 a N-1 durante un período de N cuentas: el flanco llega
    // cuando marca N-1, así que el período real es CCR1 + 1 (igual que ARR + 1).
    const uint32_t p = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_1) + 1U;
    const uint32_t h = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_2) + 1U;

    if (overflowed) {
        // Primer flanco después de un silencio: CCR1 no es un período real
        overflowed = false;
        return;
    }
    if (p == 0U) {
        return;
    }
    periodUs  = p;
    highUs    = (h <= p) ? h : p;
    hasSignal = true;
    __HAL_TIM_DISABLE_IT(htim, TIM_IT_CC1);    // hasta el próximo poll()
}

void PwmMeter::onOverflowIsr()
{
    overflowed = true;
    hasSignal  = false;
}

PwmReading PwmMeter::read() const
{
    PwmReading r{};
    // Sección crítica corta: los tres valores deben ser de la misma medición
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    r.signal   = hasSignal;
    r.periodUs = periodUs;
    r.highUs   = highUs;
    __set_PRIMASK(primask);

    r.levelHigh = (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_8) == GPIO_PIN_SET);
    return r;
}

/* ---------- Callbacks de HAL ----------
 * HAL los declara __weak en C. Sin extern "C" el compilador de C++ cambiaría
 * su nombre y HAL seguiría llamando a la versión vacía.
 * Este es el único archivo del proyecto que define estos dos callbacks.
 */
extern "C" void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM1 && htim->Channel == HAL_TIM_ACTIVE_CHANNEL_1) {
        pwmMeter.onCaptureIsr();
    }
}

extern "C" void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM1) {
        pwmMeter.onOverflowIsr();
    }
}
