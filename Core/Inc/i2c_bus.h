/**
 * i2c_bus.h
 * Utilidades comunes de los buses I2C: escaneo, traducción de errores de
 * HAL y recuperación del periférico cuando queda bloqueado.
 */
#ifndef I2C_BUS_H
#define I2C_BUS_H

#include "main.h"

enum class I2cResult : uint8_t {
    Ok,
    Nack,      // nadie respondió en esa dirección (dispositivo ausente o mal direccionado)
    Bus,       // error eléctrico del bus (BERR o pérdida de arbitraje)
    Timeout,   // el periférico no terminó a tiempo; se reinicia
};

// Convierte el resultado de una llamada HAL_I2C_... en I2cResult y, si el
// periférico quedó en un estado anómalo, lo reinicia.
I2cResult i2c_check(I2C_HandleTypeDef *hi2c, HAL_StatusTypeDef st);

// Texto corto para las respuestas "ERR <motivo>"
const char *i2c_result_text(I2cResult r);

// Busca dispositivos entre 0x08 y 0x77. Devuelve cuántos encontró, o -1 si
// el bus no está en reposo (SDA o SCL en 0: faltan pull-ups, nada conectado o
// un cortocircuito). Con el bus sano tarda unos 12 ms a 100 kHz.
int i2c_scan(I2C_HandleTypeDef *hi2c, uint8_t *found, uint8_t maxFound);

#endif /* I2C_BUS_H */
