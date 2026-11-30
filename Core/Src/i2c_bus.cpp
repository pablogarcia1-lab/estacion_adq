/**
 * i2c_bus.cpp
 */
#include "i2c_bus.h"

/*
 * Si el bus queda bloqueado (por ejemplo, se desconectó un cable a mitad de
 * una transferencia), el periférico I2C del STM32 puede quedar con la bandera
 * BUSY activa y todas las llamadas siguientes devuelven HAL_BUSY. Se
 * soluciona desinicializando y volviendo a inicializar el periférico con la
 * misma configuración que dejó CubeMX en hi2c->Init.
 */
static void i2c_recover(I2C_HandleTypeDef *hi2c)
{
    HAL_I2C_DeInit(hi2c);
    HAL_I2C_Init(hi2c);
}

I2cResult i2c_check(I2C_HandleTypeDef *hi2c, HAL_StatusTypeDef st)
{
    if (st == HAL_OK) {
        return I2cResult::Ok;
    }
    const uint32_t err = HAL_I2C_GetError(hi2c);
    if (st == HAL_ERROR && (err & HAL_I2C_ERROR_AF) != 0U && (err & ~HAL_I2C_ERROR_AF) == 0U) {
        return I2cResult::Nack;          // NACK simple: el bus está bien, no hay que reiniciar
    }
    i2c_recover(hi2c);
    if (st == HAL_TIMEOUT || st == HAL_BUSY) {
        return I2cResult::Timeout;
    }
    return I2cResult::Bus;
}

const char *i2c_result_text(I2cResult r)
{
    switch (r) {
    case I2cResult::Ok:      return "OK";
    case I2cResult::Nack:    return "I2C_NACK";
    case I2cResult::Bus:     return "I2C_BUS";
    case I2cResult::Timeout: return "I2C_TIMEOUT";
    }
    return "I2C";
}

int i2c_scan(I2C_HandleTypeDef *hi2c, uint8_t *found, uint8_t maxFound)
{
    /*
     * HAL_I2C_IsDeviceReady devuelve:
     *   HAL_OK     -> alguien respondió con ACK en esa dirección
     *   HAL_ERROR  -> nadie respondió (NACK). Ojo: en esta función HAL no carga
     *                 HAL_I2C_ERROR_AF en ErrorCode, así que no se puede usar
     *                 i2c_check para distinguirlo; HAL_ERROR aquí es "no hay nadie".
     *   HAL_BUSY / HAL_TIMEOUT -> el bus no está en reposo (sin pull-ups, nada
     *                 conectado o una línea en corto). Se aborta enseguida en vez
     *                 de esperar el timeout de HAL en las 112 direcciones.
     */
    int n = 0;
    for (uint8_t addr = 0x08; addr <= 0x77; ++addr) {
        // HAL trabaja con la dirección de 7 bits corrida un lugar a la izquierda:
        // el bit 0 del primer byte es el bit de lectura/escritura.
        const HAL_StatusTypeDef st = HAL_I2C_IsDeviceReady(hi2c, static_cast<uint16_t>(addr << 1), 1, 2);
        if (st == HAL_OK) {
            if (n < maxFound) {
                found[n] = addr;
            }
            ++n;
        } else if (st != HAL_ERROR) {
            i2c_check(hi2c, st);         // reinicia el periférico
            return -1;
        }
    }
    return n;
}
