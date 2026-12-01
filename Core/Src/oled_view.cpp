/**
 * oled_view.cpp
 *
 * Distribución de la pantalla (21 caracteres x 8 filas):
 *
 *   ESTACION ADQ  PC:SI      <- fila 0 en negativo
 *   PWM1 1000.0Hz  50.0%
 *   TIM1 1000.0Hz  50.0%     <- lo que mide el TIM1 en PA8
 *   SERVO  90°               <- o "PWM2 ..." si el canal 2 está libre
 *   CH0 1.65V [=====    ]
 *   CH1 0.80V [==       ]
 *   CH2 2.47V [=======  ]
 *   OUT ON/OFF  SEQ3         <- SEQ - si no hay secuencia
 */
#include "oled_view.h"
#include "ssd1306.h"
#include "pwm.h"
#include "pwm_meas.h"
#include "servo.h"
#include "adc_acq.h"
#include "gpio_out.h"
#include "led_seq.h"
#include "usb_link.h"
#include <cstdio>

namespace {

constexpr uint32_t REFRESH_MS = 250;
constexpr char DEG = 127;            // en la fuente, el código 127 es el símbolo de grados

uint32_t lastDraw = 0;

// Frecuencia x10 a texto: "999.8Hz", "1000.0Hz" o "25000Hz" (sin decimal desde 10 kHz)
void formatFreq(char *out, size_t size, uint32_t f10)
{
    if (f10 >= 100000U) {
        std::snprintf(out, size, "%luHz", static_cast<unsigned long>(f10 / 10U));
    } else {
        std::snprintf(out, size, "%lu.%luHz", static_cast<unsigned long>(f10 / 10U),
                      static_cast<unsigned long>(f10 % 10U));
    }
}

void drawPwm(uint8_t page, const char *name, uint32_t f10, uint32_t d10)
{
    char f[12];
    formatFreq(f, sizeof(f), f10);
    oled.printf(0, page, "%s %-9s%3lu.%lu%%", name, f,
                static_cast<unsigned long>(d10 / 10U), static_cast<unsigned long>(d10 % 10U));
}

void drawAdc(uint8_t page, uint8_t ch)
{
    const uint32_t raw = adc.latest(ch);
    const uint32_t mv = (raw * 3300U + 2047U) / 4095U;
    oled.printf(0, page, "CH%u %lu.%02luV", ch, static_cast<unsigned long>(mv / 1000U),
                static_cast<unsigned long>((mv % 1000U) / 10U));
    oled.bar(60, page, 66, raw, 4095);
}

const char *outText(const DigitalOut &o)
{
    if (o.isBlinking()) {
        return "BLK";
    }
    return o.get() ? "ON" : "OFF";
}

} // namespace

void oled_view_poll(void)
{
    const uint32_t now = HAL_GetTick();
    if (!oled.ready() || (now - lastDraw) < REFRESH_MS) {
        return;
    }
    lastDraw = now;

    oled.clear();

    oled.printf(0, 0, " ESTACION ADQ  PC:%s", usb.isConnected() ? "SI" : "NO");
    oled.invertPage(0);

    drawPwm(1, "PWM1", pwm1.freqX10(), pwm1.dutyPermille());

    const PwmReading r = pwmMeter.read();
    if (r.signal && r.periodUs > 0U) {
        const uint32_t f10 = (10000000U + r.periodUs / 2U) / r.periodUs;
        const uint32_t d10 = (r.highUs * 1000U + r.periodUs / 2U) / r.periodUs;
        drawPwm(2, "TIM1", f10, d10);
    } else {
        oled.text(0, 2, "TIM1 sin senal");
    }

    if (servo.isAttached()) {
        const uint32_t a = servo.angle();
        const uint32_t t = servo.targetAngle();
        if (a == t) {
            oled.printf(0, 3, "SERVO %3lu%c", static_cast<unsigned long>(a), DEG);
        } else {
            oled.printf(0, 3, "SERVO %3lu%c -> %lu%c", static_cast<unsigned long>(a), DEG,
                        static_cast<unsigned long>(t), DEG);
        }
    } else {
        drawPwm(3, "PWM2", pwm2.freqX10(), pwm2.dutyPermille());
    }

    drawAdc(4, 0);
    drawAdc(5, 1);
    drawAdc(6, 2);

    if (ledSeq.isRunning()) {
        oled.printf(0, 7, "OUT %s/%s  SEQ%u", outText(out1), outText(out2), ledSeq.sequence());
    } else {
        oled.printf(0, 7, "OUT %s/%s  SEQ -", outText(out1), outText(out2));
    }

    oled.flush();
}
