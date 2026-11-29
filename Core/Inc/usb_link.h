/**
 * usb_link.h
 * Capa de transporte sobre USB CDC (puerto serie virtual).
 *
 *  - Recepción: la interrupción del USB solo copia los bytes a un buffer
 *    circular. Las líneas se arman en el bucle principal.
 *  - Transmisión: las respuestas se encolan en otro buffer circular y poll()
 *    las envía cuando el endpoint del USB está libre, sin esperar.
 *  - Conexión: se considera conectado cuando el USB está configurado por el
 *    PC y una aplicación abrió el puerto (señal DTR activa).
 *
 * Este archivo lo incluyen archivos C (usbd_cdc_if.c) y C++. La parte en C
 * es solo el "puente" de dos funciones; la clase solo la ve el compilador C++.
 */
#ifndef USB_LINK_H
#define USB_LINK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Se llaman desde usbd_cdc_if.c, en contexto de interrupción del USB. */
void usb_link_rx_isr(const uint8_t *data, uint32_t len);
void usb_link_set_dtr(uint8_t dtr);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus

#include <cstddef>
#include "ring_buffer.hpp"

enum class LineStatus : uint8_t {
    None,      // todavía no hay una línea completa
    Ready,     // hay un comando listo
    TooLong,   // la línea superó LINE_MAX y se descarta
    Timeout,   // llegó parte de un comando y nunca llegó el fin de línea
    Overflow   // el buffer de recepción se llenó y se perdieron bytes
};

class UsbLink {
public:
    static constexpr size_t   LINE_MAX        = 96;    // caracteres por comando
    static constexpr uint32_t LINE_TIMEOUT_MS = 3000;  // espera máxima del fin de línea

    void init();
    void poll();                                     // en cada vuelta del while
    LineStatus readLine(char *out, size_t outSize);  // arma líneas terminadas en \n o \r

    bool write(const char *text);
    bool write(const uint8_t *data, size_t len);
    bool printf(const char *fmt, ...) __attribute__((format(printf, 2, 3)));

    bool isConfigured() const;   // el PC enumeró el dispositivo
    bool isConnected() const;    // además, una aplicación tiene el puerto abierto
    bool connectionOpened();     // true una sola vez cuando se abre el puerto
    bool connectionClosed();     // true una sola vez cuando se cierra el puerto

    size_t   txFree() const { return tx.freeSpace(); }
    uint32_t txDrops() const { return txDropCount; }

    /* Llamadas desde el puente C (contexto de interrupción). */
    void onRxIsr(const uint8_t *data, uint32_t len);
    void onDtrIsr(uint8_t dtrLevel);

private:
    static constexpr size_t TX_CHUNK = 512;   // bytes por llamada a CDC_Transmit_FS

    RingBuffer<1024> rx;
    RingBuffer<4096> tx;

    uint8_t  chunk[TX_CHUNK];   // debe quedar intacto mientras el USB lo transmite
    uint16_t pendingLen = 0;    // bytes en chunk que todavía no se entregaron al USB

    char     line[LINE_MAX + 1];
    size_t   lineLen = 0;
    bool     discarding = false;   // ignorar bytes hasta el próximo fin de línea
    uint32_t lastByteTick = 0;

    volatile uint8_t dtr = 0;
    volatile bool    rxOverflow = false;
    volatile bool    openedEvt = false;
    volatile bool    closedEvt = false;

    uint32_t txDropCount = 0;
};

extern UsbLink usb;

#endif /* __cplusplus */

#endif /* USB_LINK_H */
