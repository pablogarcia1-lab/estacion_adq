/**
 * usb_cmd.h
 * Intérprete de comandos ASCII del protocolo.
 * Recibe una línea ya armada por UsbLink, la separa en palabras y llama al
 * manejador del comando. Cada manejador valida sus argumentos y responde
 * con "OK ..." o "ERR <motivo>".
 */
#ifndef USB_CMD_H
#define USB_CMD_H

void cmd_process(char *line);

#endif /* USB_CMD_H */
