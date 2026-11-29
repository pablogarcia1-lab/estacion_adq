/**
 * ring_buffer.hpp
 * Buffer circular de bytes para un productor y un consumidor.
 *
 * Uso en el proyecto:
 *  - RX del USB: el productor es la interrupción del USB (CDC_Receive_FS)
 *    y el consumidor es el bucle principal.
 *  - TX del USB: productor y consumidor son el bucle principal.
 *
 * Como cada índice lo escribe un solo lado (head el productor, tail el
 * consumidor), no hace falta deshabilitar interrupciones. Los índices son
 * volatile para que el compilador vuelva a leerlos de memoria cada vez y no
 * use una copia vieja guardada en un registro.
 */
#ifndef RING_BUFFER_HPP
#define RING_BUFFER_HPP

#include <cstdint>
#include <cstddef>

template <size_t N>
class RingBuffer {
    static_assert(N >= 2 && (N & (N - 1)) == 0, "N debe ser potencia de 2");

public:
    // Productor. Devuelve false si el buffer está lleno (el byte se pierde).
    bool push(uint8_t b)
    {
        const uint32_t h = head;
        const uint32_t next = (h + 1U) & (N - 1U);
        if (next == tail) {
            return false;
        }
        buf[h] = b;
        head = next;          // se publica el byte solo después de escribirlo
        return true;
    }

    // Consumidor. Devuelve false si el buffer está vacío.
    bool pop(uint8_t &b)
    {
        const uint32_t t = tail;
        if (t == head) {
            return false;
        }
        b = buf[t];
        tail = (t + 1U) & (N - 1U);
        return true;
    }

    size_t count() const { return (head - tail) & (N - 1U); }
    size_t freeSpace() const { return (N - 1U) - count(); }

    // Solo debe llamarlo el consumidor: descarta todo lo pendiente.
    void clear() { tail = head; }

private:
    uint8_t buf[N];
    volatile uint32_t head = 0;   // próxima posición a escribir
    volatile uint32_t tail = 0;   // próxima posición a leer
};

#endif /* RING_BUFFER_HPP */
