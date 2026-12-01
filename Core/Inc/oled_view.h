/**
 * oled_view.h
 * Pantalla de estado en la OLED: PWM, medición del TIM1, servo, los tres
 * canales del ADC con barras, salidas y secuencia de LEDs. Se redibuja cada
 * 250 ms sin bloquear el bucle principal.
 */
#ifndef OLED_VIEW_H
#define OLED_VIEW_H

void oled_view_poll(void);

#endif /* OLED_VIEW_H */
