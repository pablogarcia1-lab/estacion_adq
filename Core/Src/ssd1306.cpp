/**
 * ssd1306.cpp
 */
#include "ssd1306.h"
#include "oled_font.h"
#include "i2c.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>

Ssd1306 oled(&hi2c2, 0x3C);

namespace {

constexpr uint32_t POWER_UP_MS   = 100;    // el SSD1306 necesita este tiempo después de encender
constexpr uint32_t RETRY_MS      = 2000;   // si no responde, se vuelve a probar cada 2 s
constexpr uint32_t DMA_TIMEOUT_MS = 100;   // 1 KB a 400 kHz son ~25 ms; con 100 ms ya algo falló
constexpr uint32_t CMD_TIMEOUT_MS = 5;

// Byte de control del SSD1306: 0x00 = lo que sigue son comandos, 0x40 = datos de imagen
constexpr uint16_t CTRL_CMD  = 0x00;
constexpr uint16_t CTRL_DATA = 0x40;

/*
 * Secuencia de encendido para un panel de 128x64 con la bomba de carga
 * interna (los módulos chinos no tienen fuente externa de 7 V a 9 V).
 */
const uint8_t INIT_CMDS[] = {
    0xAE,         // pantalla apagada mientras se configura
    0xD5, 0x80,   // divisor del reloj interno (valor recomendado)
    0xA8, 0x3F,   // multiplex 1/64: 64 filas
    0xD3, 0x00,   // sin desplazamiento vertical
    0x40,         // la línea de inicio es la 0
    0x8D, 0x14,   // bomba de carga encendida: sin esto la pantalla queda negra
    0x20, 0x00,   // direccionamiento horizontal: el buffer se manda de corrido
    0xA1,         // columnas invertidas y
    0xC8,         // filas invertidas: así el texto queda derecho con los pines arriba
    0xDA, 0x12,   // configuración de pines COM para 128x64
    0x81, 0xCF,   // contraste
    0xD9, 0xF1,   // precarga
    0xDB, 0x40,   // nivel VCOMH
    0xA4,         // mostrar el contenido de la RAM
    0xA6,         // modo normal (1 = píxel encendido)
    0x2E,         // sin desplazamiento automático
    0xAF,         // pantalla encendida
};

// Ventana completa antes de cada envío: columnas 0..127 y páginas 0..7
const uint8_t WINDOW_CMDS[] = { 0x21, 0x00, 0x7F, 0x22, 0x00, 0x07 };

} // namespace

bool Ssd1306::sendCommands(const uint8_t *cmds, uint16_t len)
{
    const HAL_StatusTypeDef st = HAL_I2C_Mem_Write(hi2c, static_cast<uint16_t>(addr << 1), CTRL_CMD,
                                                   I2C_MEMADD_SIZE_8BIT, const_cast<uint8_t *>(cmds),
                                                   len, CMD_TIMEOUT_MS);
    return st == HAL_OK;
}

bool Ssd1306::initPanel()
{
    if (HAL_I2C_IsDeviceReady(hi2c, static_cast<uint16_t>(addr << 1), 2, CMD_TIMEOUT_MS) != HAL_OK) {
        return false;
    }
    return sendCommands(INIT_CMDS, sizeof(INIT_CMDS));
}

void Ssd1306::recover()
{
    // Mismo arreglo que en i2c_bus: reiniciar el periférico deja el bus libre
    HAL_I2C_DeInit(hi2c);
    HAL_I2C_Init(hi2c);
    ++errors;
    state = State::Absent;
    lastTry = HAL_GetTick();
}

void Ssd1306::poll()
{
    const uint32_t now = HAL_GetTick();

    if (errorPending) {
        errorPending = false;
        recover();
        return;
    }

    if (state == State::Sending) {
        if ((now - sendStart) > DMA_TIMEOUT_MS) {
            recover();                 // el DMA no terminó: cable suelto o bus trabado
        }
        return;
    }
    if (state == State::Ready) {
        return;
    }

    // WaitPowerUp o Absent: intentar inicializar
    if (state == State::WaitPowerUp && now < POWER_UP_MS) {
        return;
    }
    if (state == State::Absent && (now - lastTry) < RETRY_MS) {
        return;
    }
    lastTry = now;
    if (initPanel()) {
        state = State::Ready;
        clear();
        flush();                       // pantalla en negro mientras llega el primer dibujo
    } else {
        state = State::Absent;         // sin pantalla: el resto del firmware sigue igual
    }
}

bool Ssd1306::flush()
{
    if (state != State::Ready) {
        return false;
    }
    if (!sendCommands(WINDOW_CMDS, sizeof(WINDOW_CMDS))) {
        recover();
        return false;
    }
    state = State::Sending;            // antes de arrancar: el callback puede llegar enseguida
    sendStart = HAL_GetTick();
    if (HAL_I2C_Mem_Write_DMA(hi2c, static_cast<uint16_t>(addr << 1), CTRL_DATA,
                              I2C_MEMADD_SIZE_8BIT, buf, sizeof(buf)) != HAL_OK) {
        recover();
        return false;
    }
    return true;
}

void Ssd1306::clear()
{
    if (state == State::Sending) {
        return;
    }
    std::memset(buf, 0, sizeof(buf));
}

void Ssd1306::text(uint8_t col, uint8_t page, const char *s)
{
    if (state == State::Sending || page >= PAGES) {
        return;
    }
    uint32_t x = static_cast<uint32_t>(col) * 6U;
    uint8_t *row = &buf[page * WIDTH];
    while (*s != '\0' && x + 5U < WIDTH) {
        uint8_t c = static_cast<uint8_t>(*s++);
        if (c < 32U || c > 127U) {
            c = '?';
        }
        const uint8_t *glyph = OLED_FONT_5X7[c - 32U];
        for (uint8_t i = 0; i < 5U; ++i) {
            row[x + i] = glyph[i];
        }
        row[x + 5U] = 0;               // columna de separación
        x += 6U;
    }
}

void Ssd1306::printf(uint8_t col, uint8_t page, const char *fmt, ...)
{
    char line[COLS + 1];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(line, sizeof(line), fmt, args);   // corta lo que no cabe en la fila
    va_end(args);
    text(col, page, line);
}

void Ssd1306::bar(uint8_t x, uint8_t page, uint8_t width, uint32_t value, uint32_t max)
{
    if (state == State::Sending || page >= PAGES || x >= WIDTH || max == 0U) {
        return;
    }
    if (x + width > WIDTH) {
        width = static_cast<uint8_t>(WIDTH - x);
    }
    if (value > max) {
        value = max;
    }
    const uint32_t fill = (value * (width - 2U) + max / 2U) / max;
    uint8_t *row = &buf[page * WIDTH + x];
    for (uint8_t i = 0; i < width; ++i) {
        if (i == 0U || i == width - 1U) {
            row[i] = 0x7E;             // bordes laterales
        } else if (i - 1U < fill) {
            row[i] = 0x7E;             // parte llena
        } else {
            row[i] = 0x42;             // solo el marco de arriba y de abajo
        }
    }
}

void Ssd1306::invertPage(uint8_t page)
{
    if (state == State::Sending || page >= PAGES) {
        return;
    }
    uint8_t *row = &buf[page * WIDTH];
    for (uint8_t i = 0; i < WIDTH; ++i) {
        row[i] = static_cast<uint8_t>(~row[i]);
    }
}

/*
 * Callbacks de la HAL para I2C con DMA o interrupciones. Por ahora solo el
 * I2C2 (la OLED) trabaja así; el I2C1 de los PCF8574 es bloqueante y no
 * llega a estos callbacks.
 */
extern "C" void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c == &hi2c2) {
        oled.onTxDoneIsr();
    }
}

extern "C" void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c == &hi2c2) {
        oled.onErrorIsr();
    }
}
