/**
 * buttons.h
 * Entradas locales:
 *  - Pulsadores en el PCF8574 de entradas (0x21), P0..P3.
 *    El pin INT del PCF8574 (PB1, EXTI1) avisa cuando cambia una entrada.
 *    Además se lee cada 100 ms por si el pin INT no está conectado.
 *  - Botón KEY de la placa (PA0, EXTI0).
 *
 * Acciones: P0 iniciar/detener secuencia, P1 siguiente secuencia,
 *           P2 más rápido, P3 más lento. KEY iniciar/detener secuencia
 *           (cuando se agregue la OLED, KEY pasará a cambiar de pantalla).
 */
#ifndef BUTTONS_H
#define BUTTONS_H

#include <stdint.h>

void buttons_init(void);
void buttons_poll(void);
uint8_t buttons_last_inputs(void);   // último byte leído del PCF de entradas
uint32_t buttons_key_count(void);    // veces que se presionó KEY

#endif /* BUTTONS_H */
