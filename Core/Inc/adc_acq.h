/**
 * adc_acq.h
 * Adquisición analógica: TIM2 dispara el ADC1, el ADC convierte 3 canales
 * (scan) y el DMA los guarda en un buffer circular sin usar el procesador.
 *
 * Canales lógicos del protocolo:
 *   0 -> ADC1_IN1 (PA1)  potenciómetro
 *   1 -> ADC1_IN4 (PA4)  LDR / segundo sensor
 *   2 -> ADC1_IN5 (PA5)  señal de prueba para la FFT
 *
 * Buffer DMA: FRAMES tramas de 3 muestras [IN1, IN4, IN5][IN1, IN4, IN5]...
 * HAL avisa a la mitad (HalfCplt) y al final (Cplt) de cada vuelta.
 *
 * Modos:
 *  - Lectura: devuelve la última trama completa escrita por el DMA.
 *  - Stream: cada <ms> envía la última muestra ("ADC 0 2048 1.650").
 *  - Bloque: cambia fs, junta N muestras consecutivas de un canal y las
 *    envía en una sola línea "DATA N fs v1 v2 ... vN" para la FFT.
 */
#ifndef ADC_ACQ_H
#define ADC_ACQ_H

#include "main.h"

class AdcAcq {
public:
    static constexpr uint8_t  NCH        = 3;
    static constexpr uint16_t FRAMES     = 512;     // tramas en el buffer DMA (3 KB)
    static constexpr uint16_t BLOCK_MAX  = 2048;
    static constexpr uint16_t BLOCK_MIN  = 64;
    static constexpr uint32_t FS_DEFAULT = 1000;
    static constexpr uint32_t FS_MIN     = 100;
    static constexpr uint32_t FS_MAX     = 20000;   // 3 canales x 4 us = 12 us por trama
    static constexpr uint32_t STREAM_MIN_MS = 10;
    static constexpr uint32_t STREAM_MAX_MS = 5000;
    static constexpr int      ALL = -1;

    enum class Result : uint8_t { Ok, Busy, Range };

    void begin();
    void poll();

    uint16_t latest(uint8_t ch) const;              // última muestra del canal
    static uint32_t rawToMv(uint16_t raw);          // 0..4095 -> 0..3300 mV

    Result startStream(int ch, uint32_t periodMs);  // ch 0..2 o ALL
    void   stopStream();
    bool   isStreaming() const { return streamOn; }

    Result startBlock(uint8_t ch, uint16_t n, uint32_t fs);
    void   abortBlock();
    bool   isSendingBlock() const { return state == State::Sending; }

    uint32_t fsConfigX100() const;                  // fs programada x100
    uint32_t fsMeasuredX100() const;                // fs medida con el contador DWT x100 (0 = midiendo)
    uint32_t errorCount() const { return errors; }

    // Llamadas desde los callbacks de HAL (interrupción del DMA)
    void onHalfIsr(bool secondHalf);
    void onErrorIsr() { restartPending = true; }

private:
    enum class State : uint8_t { Idle, Arming, Collecting, Sending };

    void setFs(uint32_t fs);
    void sendBlockChunk();

    uint16_t buf[FRAMES * NCH];          // destino del DMA
    uint16_t block[BLOCK_MAX];           // muestras del bloque para la FFT

    uint32_t arr = 0;                    // ARR del TIM2 (fs = 1 MHz / (ARR + 1))

    // stream
    bool     streamOn = false;
    int      streamCh = 0;
    uint32_t streamMs = 100;
    uint32_t lastStream = 0;

    // bloque
    volatile State state = State::Idle;
    uint8_t  blockCh = 0;
    uint16_t blockN = 0;
    volatile uint16_t blockCount = 0;
    uint16_t sendIdx = 0;
    uint32_t blockFsX100 = 0;

    // medición de fs real
    volatile uint32_t lastHalfCycles = 0;
    volatile uint32_t halfPeriodCycles = 0;   // 0 = todavía midiendo
    volatile bool     measSkip = true;        // el primer intervalo tras cambiar fs mezcla dos fs

    volatile bool restartPending = false;
    uint32_t errors = 0;
};

extern AdcAcq adc;

#endif /* ADC_ACQ_H */
