/**
 * gpio_out.h
 * Salidas digitales OUT1 y OUT2.
 *
 * La clase trabaja con el estado lógico (ON = carga activada) y oculta si
 * la salida es activa en alto o en bajo. OUT1 es el LED de la placa (PC13),
 * que enciende con 0; OUT2 (PB12) enciende con 1.
 */
#ifndef GPIO_OUT_H
#define GPIO_OUT_H

#include "main.h"

class DigitalOut {
public:
    DigitalOut(GPIO_TypeDef *port, uint16_t pin, bool activeLow)
        : port(port), pin(pin), activeLow(activeLow) {}

    static constexpr uint32_t BLINK_MIN_MS = 50;
    static constexpr uint32_t BLINK_MAX_MS = 5000;

    void set(bool on);      // ON u OFF fijo (cancela el parpadeo)
    void toggle();          // alterna una vez (cancela el parpadeo)
    void blink(uint32_t halfPeriodMs);   // alterna sola cada halfPeriodMs hasta ON u OFF
    void poll();            // avanza el parpadeo; llamar en cada vuelta del bucle
    bool get() const;       // lee el nivel real del pin y lo traduce a ON/OFF
    bool isBlinking() const { return blinking; }
    uint32_t blinkMs() const { return blinkHalf; }

private:
    void write(bool on);

    GPIO_TypeDef *port;
    uint16_t      pin;
    bool          activeLow;
    bool          blinking  = false;
    uint32_t      blinkHalf = 500;
    uint32_t      lastBlink = 0;
};

extern DigitalOut out1;
extern DigitalOut out2;

DigitalOut *out_get(unsigned n);   // 1 o 2; nullptr si no existe
void out_poll(void);               // parpadeo de las dos salidas

#endif /* GPIO_OUT_H */
