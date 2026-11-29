/**
 * app.cpp
 * Bucle principal cooperativo: cada módulo hace una parte pequeña de su
 * trabajo y devuelve el control. Ninguna función espera ni usa HAL_Delay.
 */
#include "app.h"
#include "usb_link.h"
#include "usb_cmd.h"

void app_init(void)
{
    usb.init();
}

void app_loop(void)
{
    usb.poll();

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
