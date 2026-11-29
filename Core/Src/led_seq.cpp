/**
 * led_seq.cpp
 */
#include "led_seq.h"

LedSequencer ledSeq(pcfLeds);

static constexpr uint8_t MASK = static_cast<uint8_t>((1U << LedSequencer::NUM_LEDS) - 1U);

/*
 * Patrón de cada secuencia en el paso "step" (bit 0 = LED de P0):
 *  1 adelante, 2 atrás, 3 ida y vuelta, 4 progresivo (se llena y se vacía),
 *  5 de los extremos al centro, 6 alternancia, 7 todos encendidos / apagados.
 */
uint8_t LedSequencer::pattern(uint32_t s) const
{
    const uint32_t n = NUM_LEDS;
    switch (seq) {
    case 1:
        return static_cast<uint8_t>(1U << (s % n));
    case 2:
        return static_cast<uint8_t>(1U << (n - 1U - (s % n)));
    case 3: {
        const uint32_t len = 2U * n - 2U;          // 0 1 2 3 2 1 | 0 1 2 3 ...
        const uint32_t k = s % len;
        const uint32_t pos = (k < n) ? k : (len - k);
        return static_cast<uint8_t>(1U << pos);
    }
    case 4: {
        const uint32_t k = s % (2U * n);           // 0001 0011 0111 1111 1110 1100 1000 0000
        if (k < n) {
            return static_cast<uint8_t>((1U << (k + 1U)) - 1U);
        }
        return static_cast<uint8_t>(MASK & ~((1U << (k - n + 1U)) - 1U));
    }
    case 5: {
        const uint32_t half = n / 2U;               // 1001 0110 | 1001 0110 ...
        const uint32_t len = (half > 1U) ? 2U * half - 2U : 1U;
        const uint32_t k = s % len;
        const uint32_t i = (k < half) ? k : (len - k);
        return static_cast<uint8_t>((1U << i) | (1U << (n - 1U - i)));
    }
    case 6:
        return static_cast<uint8_t>(((s % 2U) ? 0xAAU : 0x55U) & MASK);
    case 7:
        return (s % 2U) ? 0U : MASK;
    default:
        return 0;
    }
}

I2cResult LedSequencer::start(uint8_t newSeq, uint32_t newPeriod)
{
    if (newSeq >= 1U && newSeq <= NUM_SEQ) {
        seq = newSeq;
    }
    if (newPeriod >= PERIOD_MIN && newPeriod <= PERIOD_MAX) {
        periodMs = newPeriod;
    }
    step = 0;
    // Primer paso inmediato: así se sabe enseguida si el PCF responde
    const I2cResult r = pcf.write(static_cast<uint8_t>(~pattern(step)));
    running = (r == I2cResult::Ok);
    lastTick = HAL_GetTick();
    return r;
}

void LedSequencer::stop()
{
    running = false;
    pcf.write(0xFF);           // todos en 1 = LEDs apagados
}

void LedSequencer::toggleRun()
{
    if (running) {
        stop();
    } else {
        start(seq, periodMs);
    }
}

void LedSequencer::next()
{
    seq = (seq >= NUM_SEQ) ? 1U : static_cast<uint8_t>(seq + 1U);
    if (running) {
        start(seq, periodMs);
    }
}

void LedSequencer::faster()
{
    periodMs = (periodMs / 2U < PERIOD_MIN) ? PERIOD_MIN : periodMs / 2U;
}

void LedSequencer::slower()
{
    periodMs = (periodMs * 2U > PERIOD_MAX) ? PERIOD_MAX : periodMs * 2U;
}

void LedSequencer::poll()
{
    if (!running) {
        return;
    }
    const uint32_t now = HAL_GetTick();
    if (now - lastTick < periodMs) {
        return;
    }
    lastTick = now;
    ++step;
    if (pcf.write(static_cast<uint8_t>(~pattern(step))) != I2cResult::Ok) {
        running = false;       // el expansor dejó de responder: se detiene
    }
}
