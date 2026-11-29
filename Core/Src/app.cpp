/**
 * app.cpp
 * Bucle principal cooperativo: cada módulo hace una parte pequeña de su
 * trabajo y devuelve el control. Ninguna función espera ni usa HAL_Delay.
 */
#include "app.h"
#include "usb_link.h"
#include "usb_cmd.h"
#include "gpio_out.h"
#include "pwm.h"
#include "pwm_meas.h"
#include "servo.h"
#include "pcf8574.h"
#include "led_seq.h"
#include "buttons.h"

void app_init(void)
{
    usb.init();

    out1.set(false);
    out2.set(false);

    pwm1.begin(1000, 500);     // 1 kHz, 50 %
    pwm2.begin(50, 75);        // 50 Hz; el servo fija enseguida el pulso de 1,5 ms
    servo.begin();
    pwmMeter.begin();

    pcfLeds.write(0xFF);       // LEDs apagados (activos en bajo)
    buttons_init();
}

void app_loop(void)
{
    usb.poll();
    servo.poll();
    pwmMeter.poll();
    ledSeq.poll();
    buttons_poll();

    if (usb.connectionOpened()) {
        // Etapas siguientes: avisar a la OLED que hay un PC conectado.
    }
    if (usb.connectionClosed()) {
        // Etapas siguientes: detener ADC STREAM si estaba activo.
    }

    char line[UsbLink::LINE_MAX + 1];
    switch (usb.readLine(line, sizeof(line))) {
    case LineStatus::Ready:    cmd_process(line);               break;
    case LineStatus::TooLong:  usb.write("ERR LINE_TOO_LONG\n"); break;
    case LineStatus::Timeout:  usb.write("ERR TIMEOUT\n");       break;
    case LineStatus::Overflow: usb.write("ERR RX_OVERFLOW\n");   break;
    case LineStatus::None:                                      break;
    }
}
