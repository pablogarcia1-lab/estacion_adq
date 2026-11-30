/**
 * led_seq.h
 * Secuencias de LEDs sobre el PCF8574 de salidas (las mismas 7 de los
 * laboratorios de GPIO). Se ejecutan con HAL_GetTick, sin HAL_Delay.
 *
 * Trabaja con un patrón lógico (bit en 1 = LED encendido). Como los LEDs del
 * PCF8574 encienden con 0, al escribir se invierte el byte.
 */
#ifndef LED_SEQ_H
#define LED_SEQ_H

#include "pcf8574.h"

class LedSequencer {
public:
    static constexpr uint8_t  NUM_LEDS   = 8;     // las secuencias recorren P0..P7 aunque no todos tengan LED
    static constexpr uint8_t  NUM_SEQ    = 7;
    static constexpr uint32_t PERIOD_MIN = 50;    // ms entre pasos
    static constexpr uint32_t PERIOD_MAX = 2000;

    explicit LedSequencer(Pcf8574 &pcf) : pcf(pcf) {}

    I2cResult start(uint8_t seq, uint32_t periodMs);   // seq 1..7
    void stop();                                      // detiene y apaga los LEDs
    void pause() { running = false; }                 // detiene sin tocar los LEDs (PCF WR manual)
    void poll();

    void toggleRun();
    void next();                 // pasa a la siguiente secuencia (7 -> 1)
    void faster();
    void slower();

    bool     isRunning() const { return running; }
    uint8_t  sequence() const  { return seq; }
    uint32_t period() const    { return periodMs; }

private:
    uint8_t pattern(uint32_t step) const;

    Pcf8574 &pcf;
    bool     running  = false;
    uint8_t  seq      = 1;
    uint32_t periodMs = 200;
    uint32_t step     = 0;
    uint32_t lastTick = 0;
};

extern LedSequencer ledSeq;

#endif /* LED_SEQ_H */
