/**
 * gpio_out.cpp
 */
#include "gpio_out.h"

// OUT1_Pin, OUT1_GPIO_Port, etc. salen de las etiquetas puestas en CubeMX (main.h)
DigitalOut out1(OUT1_GPIO_Port, OUT1_Pin, true);    // LED de la placa, activo en bajo
DigitalOut out2(OUT2_GPIO_Port, OUT2_Pin, false);   // LED externo, activo en alto

void DigitalOut::write(bool on)
{
    const bool level = activeLow ? !on : on;
    HAL_GPIO_WritePin(port, pin, level ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void DigitalOut::set(bool on)
{
    blinking = false;
    write(on);
}

void DigitalOut::toggle()
{
    blinking = false;
    HAL_GPIO_TogglePin(port, pin);
}

void DigitalOut::blink(uint32_t halfPeriodMs)
{
    blinkHalf = halfPeriodMs;
    blinking = true;
    lastBlink = HAL_GetTick();
    HAL_GPIO_TogglePin(port, pin);      // primer cambio inmediato
}

// Mismo método que en el laboratorio 2: HAL_GetTick en lugar de HAL_Delay
void DigitalOut::poll()
{
    if (!blinking) {
        return;
    }
    const uint32_t now = HAL_GetTick();
    if (now - lastBlink >= blinkHalf) {
        lastBlink = now;
        HAL_GPIO_TogglePin(port, pin);
    }
}

bool DigitalOut::get() const
{
    const bool level = (HAL_GPIO_ReadPin(port, pin) == GPIO_PIN_SET);
    return activeLow ? !level : level;
}

void out_poll(void)
{
    out1.poll();
    out2.poll();
}

DigitalOut *out_get(unsigned n)
{
    switch (n) {
    case 1:  return &out1;
    case 2:  return &out2;
    default: return nullptr;
    }
}
