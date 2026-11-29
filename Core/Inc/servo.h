/**
 * servo.h
 * Servo SG90 sobre el PWM 2 (TIM4_CH3, PB8).
 *
 * Señal: 50 Hz (período de 20 ms) con un pulso de 1 a 2 ms según el ángulo.
 * Para no pedir picos de corriente grandes, el pulso no salta de golpe:
 * avanza STEP_US cada STEP_MS hasta llegar al objetivo (rampa).
 */
#ifndef SERVO_H
#define SERVO_H

#include "pwm.h"

class Servo {
public:
    // Valores seguros de partida. Se pueden ampliar después de probar el servo
    // (muchos SG90 llegan a 180° con unos 500 a 2400 µs).
    static constexpr uint16_t MIN_US  = 1000;
    static constexpr uint16_t MAX_US  = 2000;
    static constexpr uint16_t STEP_US = 10;   // 10 µs cada 10 ms: todo el recorrido en ~1 s
    static constexpr uint32_t STEP_MS = 10;

    explicit Servo(PwmChannel &pwm) : pwm(pwm) {}

    void begin();
    void poll();                    // avanza la rampa; llamar en cada vuelta del bucle
    bool setAngle(uint32_t deg);    // 0..180
    void detach() { attached = false; }   // el PWM 2 pasa a uso genérico
    bool isAttached() const { return attached; }

    uint32_t angle() const;         // ángulo actual (en la rampa)
    uint32_t targetAngle() const;

private:
    static uint16_t degToUs(uint32_t deg);
    static uint32_t usToDeg(uint16_t us);

    PwmChannel &pwm;
    bool     attached = false;
    uint16_t currentUs = 1500;
    uint16_t targetUs  = 1500;
    uint32_t lastStep  = 0;
};

extern Servo servo;

#endif /* SERVO_H */
