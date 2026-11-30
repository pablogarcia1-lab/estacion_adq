/**
 * pcf8574.cpp
 */
#include "pcf8574.h"
#include "i2c.h"

Pcf8574 pcfLeds(&hi2c1, 0x20);
Pcf8574 pcfKeys(&hi2c1, 0x21);

I2cResult Pcf8574::write(uint8_t value)
{
    const HAL_StatusTypeDef st =
        HAL_I2C_Master_Transmit(hi2c, static_cast<uint16_t>(addr << 1), &value, 1, TIMEOUT_MS);
    const I2cResult r = i2c_check(hi2c, st);
    present = (r == I2cResult::Ok);
    if (present) {
        shadow = value;
    }
    return r;
}

I2cResult Pcf8574::read(uint8_t &value)
{
    const HAL_StatusTypeDef st =
        HAL_I2C_Master_Receive(hi2c, static_cast<uint16_t>(addr << 1), &value, 1, TIMEOUT_MS);
    const I2cResult r = i2c_check(hi2c, st);
    present = (r == I2cResult::Ok);
    return r;
}

bool Pcf8574::probe()
{
    const HAL_StatusTypeDef st = HAL_I2C_IsDeviceReady(hi2c, static_cast<uint16_t>(addr << 1), 2, TIMEOUT_MS);
    if (st != HAL_OK && st != HAL_ERROR) {
        i2c_check(hi2c, st);             // BUSY o TIMEOUT: reiniciar el periférico
    }
    present = (st == HAL_OK);            // HAL_ERROR aquí significa NACK (nadie respondió)
    return present;
}
