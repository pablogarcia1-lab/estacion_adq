/**
 * ssd1306.h
 * Driver mínimo para la pantalla OLED SSD1306 de 128x64 por I2C.
 *
 * Se dibuja en un buffer de 1024 bytes en la RAM del STM32 (8 páginas de
 * 128 columnas; cada byte son 8 píxeles en vertical). flush() manda el
 * buffer completo por DMA y vuelve de inmediato: la transferencia dura unos
 * 25 ms a 400 kHz y la CPU sigue con el bucle mientras tanto. Mientras el DMA
 * lee el buffer no se puede dibujar (busy() == true).
 *
 * No hay esperas bloqueantes largas: la inicialización se hace en poll(),
 * cuando ya pasaron 100 ms desde el arranque (lo que pide el SSD1306 al
 * encenderse), y si la pantalla no responde se reintenta cada 2 s.
 */
#ifndef SSD1306_H
#define SSD1306_H

#include "main.h"

class Ssd1306 {
public:
    static constexpr uint8_t  WIDTH  = 128;
    static constexpr uint8_t  HEIGHT = 64;
    static constexpr uint8_t  PAGES  = HEIGHT / 8;
    static constexpr uint8_t  COLS   = WIDTH / 6;   // 21 caracteres de 6 px por fila

    Ssd1306(I2C_HandleTypeDef *hi2c, uint8_t addr7) : hi2c(hi2c), addr(addr7) {}

    void poll();                 // inicialización diferida y vigilancia del DMA
    bool ready() const   { return state == State::Ready; }
    bool busy() const    { return state == State::Sending; }
    uint8_t  address() const    { return addr; }
    uint32_t errorCount() const { return errors; }

    // Dibujo sobre el buffer (solo si ready())
    void clear();
    void text(uint8_t col, uint8_t page, const char *s);   // col en caracteres (0..20), page 0..7
    void printf(uint8_t col, uint8_t page, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
    void bar(uint8_t x, uint8_t page, uint8_t width, uint32_t value, uint32_t max);  // barra de 6 px de alto
    void invertPage(uint8_t page);                           // fila en negativo (título)

    bool flush();                // inicia el envío por DMA; false si no se pudo

    // Llamadas desde los callbacks de la HAL
    void onTxDoneIsr()  { if (state == State::Sending) state = State::Ready; }
    void onErrorIsr()   { errorPending = true; }

private:
    enum class State : uint8_t { WaitPowerUp, Ready, Sending, Absent };

    bool sendCommands(const uint8_t *cmds, uint16_t len);
    bool initPanel();
    void recover();

    I2C_HandleTypeDef *hi2c;
    uint8_t  addr;
    volatile State state = State::WaitPowerUp;
    volatile bool  errorPending = false;
    uint32_t lastTry   = 0;
    uint32_t sendStart = 0;
    uint32_t errors    = 0;
    uint8_t  buf[WIDTH * PAGES] = {};
};

extern Ssd1306 oled;

#endif /* SSD1306_H */
