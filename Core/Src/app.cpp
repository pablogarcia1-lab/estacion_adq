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
#include "adc_acq.h"
#include "ssd1306.h"
#include "oled_view.h"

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
    adc.begin();
}

void app_loop(void)
{
    usb.poll();
    out_poll();
    servo.poll();
    pwmMeter.poll();
    ledSeq.poll();
    buttons_poll();
    adc.poll();
    oled.poll();          // enciende la pantalla y vigila el DMA del I2C2
    oled_view_poll();     // redibuja el estado cada 250 ms

    (void)usb.connectionOpened();   // la OLED muestra PC:SI/NO consultando isConnected()
    if (usb.connectionClosed()) {
        // Nadie escucha: se detiene el envío continuo para no llenar la cola
        adc.stopStream();
        adc.abortBlock();
    }

    // Mientras se envía un bloque DATA no se atienden comandos: su respuesta
    // quedaría en medio de la línea. Los bytes esperan en el buffer de RX.
    if (adc.isSendingBlock()) {
        return;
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
