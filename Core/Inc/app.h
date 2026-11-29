/**
 * app.h
 * Punto de entrada de la aplicación. main.cpp solo inicializa los
 * periféricos generados por CubeMX y luego llama a estas dos funciones.
 */
#ifndef APP_H
#define APP_H

void app_init(void);   // una vez, después de los MX_..._Init()
void app_loop(void);   // en cada vuelta del while(1); nunca debe bloquear

#endif /* APP_H */
