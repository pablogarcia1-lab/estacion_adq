/**
 * buttons.cpp
 */
#include "buttons.h"
#include "main.h"
#include "pcf8574.h"
#include "led_seq.h"

namespace {

constexpr uint32_t POLL_MS     = 100;   // lectura de respaldo si no hay interrupción
constexpr uint32_t DEBOUNCE_MS = 150;   // tiempo mínimo entre dos pulsaciones del mismo botón

volatile bool pcfIntFlag = false;       // lo levanta la interrupción de PB1
volatile bool keyFlag    = false;       // lo levanta la interrupción de PA0

uint8_t  lastInputs = 0xFF;             // todos en 1 = nada presionado
uint32_t lastPoll   = 0;
uint32_t lastPress[4] = {0, 0, 0, 0};
uint32_t lastKey    = 0;
uint32_t keyCount   = 0;

void onPressed(uint8_t bit)
{
    switch (bit) {
    case 0: ledSeq.toggleRun(); break;
    case 1: ledSeq.next();      break;
    case 2: ledSeq.faster();    break;
    case 3: ledSeq.slower();    break;
    default:                    break;
    }
}

void readKeys(uint32_t now)
{
    uint8_t v;
    if (pcfKeys.read(v) != I2cResult::Ok) {
        return;                              // expansor ausente: no hay nada que hacer
    }
    // Flanco de bajada: el bit estaba en 1 (suelto) y ahora está en 0 (presionado)
    const uint8_t pressed = static_cast<uint8_t>(lastInputs & ~v);
    lastInputs = v;
    for (uint8_t b = 0; b < 4U; ++b) {
        if ((pressed & (1U << b)) != 0U && (now - lastPress[b]) > DEBOUNCE_MS) {
            lastPress[b] = now;
            onPressed(b);
        }
    }
}

} // namespace

void buttons_init(void)
{
    // Pines del PCF de entradas en 1: así funcionan como entradas con pull-up débil
    pcfKeys.write(0xFF);
    lastPoll = HAL_GetTick();
}

void buttons_poll(void)
{
    const uint32_t now = HAL_GetTick();

    if (pcfIntFlag || (now - lastPoll) >= POLL_MS) {
        pcfIntFlag = false;
        lastPoll = now;
        readKeys(now);                       // leer el PCF también libera su pin INT
    }

    if (keyFlag) {
        keyFlag = false;
        if (now - lastKey > DEBOUNCE_MS) {
            lastKey = now;
            ++keyCount;
            ledSeq.toggleRun();
        }
    }
}

uint8_t buttons_last_inputs(void) { return lastInputs; }
uint32_t buttons_key_count(void)  { return keyCount; }

/*
 * Callback de HAL para todas las líneas EXTI. En la interrupción solo se
 * levanta la bandera: la lectura I2C se hace en el bucle principal.
 * Único lugar del proyecto que define este callback.
 */
extern "C" void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == PCF_INT_Pin) {
        pcfIntFlag = true;
    } else if (GPIO_Pin == KEY_Pin) {
        keyFlag = true;
    }
}
