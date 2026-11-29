/**
 * pcf8574.h
 * Expansor de 8 E/S por I2C (TI PCF8574).
 *
 * El chip no tiene registros: escribir un byte fija los 8 pines y leer un
 * byte devuelve el nivel real de los 8 pines.
 *
 * Los pines son cuasi-bidireccionales:
 *  - En 0 el transistor interno absorbe corriente (sirve para encender un LED
 *    conectado desde 3,3 V con su resistencia).
 *  - En 1 solo hay una fuente de corriente débil que hace de pull-up. Por eso,
 *    para usar un pin como entrada primero se escribe un 1 y después se lee:
 *    un pulsador a GND lo lleva a 0.
 *
 * Direcciones de 7 bits: 0100 A2 A1 A0 -> 0x20 a 0x27 (PCF8574A: 0x38 a 0x3F).
 */
#ifndef PCF8574_H
#define PCF8574_H

#include "main.h"
#include "i2c_bus.h"

class Pcf8574 {
public:
    static constexpr uint32_t TIMEOUT_MS = 5;   // 2 bytes a 100 kHz tardan ~0,2 ms

    Pcf8574(I2C_HandleTypeDef *hi2c, uint8_t addr7) : hi2c(hi2c), addr(addr7) {}

    I2cResult write(uint8_t value);
    I2cResult read(uint8_t &value);
    bool      probe();                      // true si el chip responde

    uint8_t address() const { return addr; }
    uint8_t lastWritten() const { return shadow; }   // último byte escrito con éxito
    bool    isPresent() const { return present; }

    static bool validAddress(uint32_t a)
    {
        return (a >= 0x20U && a <= 0x27U) || (a >= 0x38U && a <= 0x3FU);
    }

private:
    I2C_HandleTypeDef *hi2c;
    uint8_t addr;
    uint8_t shadow  = 0xFF;   // al encender, el PCF8574 arranca con todos los pines en 1
    bool    present = false;
};

extern Pcf8574 pcfLeds;     // 0x20: LEDs (activos en bajo)
extern Pcf8574 pcfKeys;     // 0x21: pulsadores a GND

#endif /* PCF8574_H */
