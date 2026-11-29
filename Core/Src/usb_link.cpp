/**
 * usb_link.cpp
 * Implementación de la capa de transporte USB CDC. Ver usb_link.h.
 */
#include "usb_link.h"
#include "main.h"            // HAL_GetTick
#include "usbd_cdc_if.h"     // CDC_Transmit_FS, CDC_IsTxBusy, CDC_IsConfigured

#include <cstdarg>
#include <cstdio>
#include <cstring>

UsbLink usb;

/* ---------- Puente C: lo llama usbd_cdc_if.c dentro de la interrupción ---------- */

extern "C" void usb_link_rx_isr(const uint8_t *data, uint32_t len)
{
    usb.onRxIsr(data, len);
}

extern "C" void usb_link_set_dtr(uint8_t dtr)
{
    usb.onDtrIsr(dtr);
}

/* ---------- Contexto de interrupción: solo copiar y marcar banderas ---------- */

void UsbLink::onRxIsr(const uint8_t *data, uint32_t len)
{
    for (uint32_t i = 0; i < len; ++i) {
        if (!rx.push(data[i])) {
            rxOverflow = true;     // el bucle principal lo reporta
            break;
        }
    }
}

void UsbLink::onDtrIsr(uint8_t dtrLevel)
{
    if (dtrLevel && !dtr) {
        openedEvt = true;
    } else if (!dtrLevel && dtr) {
        closedEvt = true;
    }
    dtr = dtrLevel;
}

/* ---------- Bucle principal ---------- */

void UsbLink::init()
{
    lineLen = 0;
    discarding = false;
    pendingLen = 0;
    lastByteTick = HAL_GetTick();
}

bool UsbLink::isConfigured() const
{
    return CDC_IsConfigured() != 0U;
}

bool UsbLink::isConnected() const
{
    return isConfigured() && (dtr != 0U);
}

bool UsbLink::connectionOpened()
{
    if (!openedEvt) {
        return false;
    }
    openedEvt = false;
    // Lo que quedó en la cola mientras el puerto estaba cerrado ya no sirve.
    tx.clear();
    pendingLen = 0;
    return true;
}

bool UsbLink::connectionClosed()
{
    if (!closedEvt) {
        return false;
    }
    closedEvt = false;
    return true;
}

/*
 * Envía lo que haya en la cola sin esperar nunca.
 * CDC_Transmit_FS no copia los datos: el USB los lee directamente de chunk
 * mientras transmite. Por eso chunk solo se vuelve a llenar cuando el
 * endpoint quedó libre (CDC_IsTxBusy() == 0).
 */
void UsbLink::poll()
{
    if (!isConfigured()) {
        tx.clear();
        pendingLen = 0;
        return;
    }

    if (CDC_IsTxBusy()) {
        return;                       // la transferencia anterior sigue en curso
    }

    if (pendingLen == 0U) {
        uint8_t b;
        size_t n = 0;
        while (n < TX_CHUNK && tx.pop(b)) {
            chunk[n++] = b;
        }
        pendingLen = static_cast<uint16_t>(n);
    }

    if (pendingLen > 0U && CDC_Transmit_FS(chunk, pendingLen) == USBD_OK) {
        pendingLen = 0;
    }
}

/*
 * Arma una línea con los bytes recibidos. Acepta \n, \r o \r\n como fin de
 * línea, así funciona con Python y con terminales que solo mandan \r.
 * Devuelve como máximo una línea por llamada para no frenar el bucle.
 */
LineStatus UsbLink::readLine(char *out, size_t outSize)
{
    if (rxOverflow) {
        rxOverflow = false;
        lineLen = 0;
        discarding = true;            // la línea actual quedó incompleta
        return LineStatus::Overflow;
    }

    uint8_t b;
    while (rx.pop(b)) {
        lastByteTick = HAL_GetTick();

        if (b == '\n' || b == '\r') {
            if (discarding) {
                discarding = false;
                lineLen = 0;
                continue;
            }
            if (lineLen == 0U) {
                continue;             // línea vacía o el \n de un \r\n
            }
            const size_t n = (lineLen < outSize - 1U) ? lineLen : (outSize - 1U);
            std::memcpy(out, line, n);
            out[n] = '\0';
            lineLen = 0;
            return LineStatus::Ready;
        }

        if (discarding) {
            continue;
        }
        if (b < 0x20U || b > 0x7EU) {
            continue;                 // se ignoran caracteres no imprimibles
        }
        if (lineLen >= LINE_MAX) {
            lineLen = 0;
            discarding = true;
            return LineStatus::TooLong;
        }
        line[lineLen++] = static_cast<char>(b);
    }

    if (lineLen > 0U && (HAL_GetTick() - lastByteTick) > LINE_TIMEOUT_MS) {
        lineLen = 0;
        return LineStatus::Timeout;
    }
    return LineStatus::None;
}

/*
 * Encola un mensaje completo o nada. Si no cabe entero se descarta y se
 * cuenta, para que el PC nunca reciba una respuesta cortada a la mitad.
 */
bool UsbLink::write(const uint8_t *data, size_t len)
{
    if (!isConfigured()) {
        return false;
    }
    if (len > tx.freeSpace()) {
        ++txDropCount;
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        tx.push(data[i]);
    }
    return true;
}

bool UsbLink::write(const char *text)
{
    return write(reinterpret_cast<const uint8_t *>(text), std::strlen(text));
}

bool UsbLink::printf(const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) {
        return false;
    }
    const size_t len = (static_cast<size_t>(n) < sizeof(buf)) ? static_cast<size_t>(n)
                                                                : sizeof(buf) - 1U;
    return write(reinterpret_cast<const uint8_t *>(buf), len);
}
