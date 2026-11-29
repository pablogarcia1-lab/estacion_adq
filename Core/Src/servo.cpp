/**
 * servo.cpp
 */
#include "servo.h"

Servo servo(pwm2);

void Servo::begin()
{
    pwm.setFrequency(50);
    currentUs = targetUs = (MIN_US + MAX_US) / 2U;   // arranca centrado (90°)
    pwm.setPulseUs(currentUs);
    attached = true;
    lastStep = HAL_GetTick();
}

bool Servo::setAngle(uint32_t deg)
{
    if (deg > 180U) {
        return false;
    }
    if (!attached) {
        // Venía de uso genérico (PWM 2 FREQ/DUTY): volver a 50 Hz sin mover el pulso de golpe
        pwm.setFrequency(50);
        pwm.setPulseUs(currentUs);
        attached = true;
    }
    targetUs = degToUs(deg);
    return true;
}

void Servo::poll()
{
    if (!attached || currentUs == targetUs) {
        return;
    }
    const uint32_t now = HAL_GetTick();
    if (now - lastStep < STEP_MS) {
        return;
    }
    lastStep = now;

    if (currentUs < targetUs) {
        currentUs = (targetUs - currentUs > STEP_US) ? currentUs + STEP_US : targetUs;
    } else {
        currentUs = (currentUs - targetUs > STEP_US) ? currentUs - STEP_US : targetUs;
    }
    pwm.setPulseUs(currentUs);
}

uint32_t Servo::angle() const       { return usToDeg(currentUs); }
uint32_t Servo::targetAngle() const { return usToDeg(targetUs); }

uint16_t Servo::degToUs(uint32_t deg)
{
    return static_cast<uint16_t>(MIN_US + ((MAX_US - MIN_US) * deg + 90U) / 180U);
}

uint32_t Servo::usToDeg(uint16_t us)
{
    return ((us - MIN_US) * 180U + (MAX_US - MIN_US) / 2U) / (MAX_US - MIN_US);
}
