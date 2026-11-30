/**
 * adc_acq.cpp
 */
#include "adc_acq.h"
#include "adc.h"
#include "tim.h"
#include "usb_link.h"

#include <cstdio>

AdcAcq adc;

static constexpr uint32_t BUF_LEN    = AdcAcq::FRAMES * AdcAcq::NCH;
static constexpr uint32_t CPU_HZ     = 96000000U;
static constexpr uint32_t TIM2_TICK  = 1000000U;   // PSC = 95 -> 1 MHz
static constexpr uint32_t VREF_MV    = 3300U;      // VDDA nominal; se puede calibrar con multímetro

/* ---------- Inicio ---------- */

void AdcAcq::begin()
{
    /*
     * Contador de ciclos DWT del Cortex-M4: cuenta a 96 MHz desde que se
     * habilita. Se usa para medir cuánto tarda el DMA en llenar medio buffer
     * y de ahí calcular la frecuencia de muestreo real.
     */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    setFs(FS_DEFAULT);
    HAL_ADC_Start_DMA(&hadc1, reinterpret_cast<uint32_t *>(buf), BUF_LEN);
    HAL_TIM_Base_Start(&htim2);     // desde aquí cada update del TIM2 dispara una trama
}

void AdcAcq::setFs(uint32_t fs)
{
    // fs = 1 MHz / (ARR + 1), redondeando ARR al entero más cercano
    arr = (TIM2_TICK + fs / 2U) / fs - 1U;
    __HAL_TIM_SET_AUTORELOAD(&htim2, arr);
    htim2.Instance->EGR = TIM_EGR_UG;      // aplicar ya, sin esperar el período anterior
    // La medición anterior ya no vale; el próximo intervalo mezcla las dos fs y se descarta
    halfPeriodCycles = 0;
    measSkip = true;
}

uint32_t AdcAcq::fsConfigX100() const
{
    return (TIM2_TICK * 100U + (arr + 1U) / 2U) / (arr + 1U);
}

uint32_t AdcAcq::fsMeasuredX100() const
{
    const uint32_t cyc = halfPeriodCycles;
    if (cyc == 0U) {
        return 0;
    }
    // medio buffer = FRAMES/2 tramas en "cyc" ciclos de 96 MHz
    const uint64_t num = static_cast<uint64_t>(FRAMES / 2U) * CPU_HZ * 100U;
    return static_cast<uint32_t>((num + cyc / 2U) / cyc);
}

/* ---------- Lectura ---------- */

uint32_t AdcAcq::rawToMv(uint16_t raw)
{
    // V = raw * Vref / 4095  (12 bits: 0 -> 0 V, 4095 -> Vref)
    return (static_cast<uint32_t>(raw) * VREF_MV + 2047U) / 4095U;
}

uint16_t AdcAcq::latest(uint8_t ch) const
{
    /*
     * NDTR (contador del DMA) dice cuántas transferencias faltan para el
     * final del buffer. Con eso se sabe hasta dónde escribió el DMA y se
     * toma la última trama completa, nunca una a medio escribir.
     */
    const uint32_t ndtr = __HAL_DMA_GET_COUNTER(hadc1.DMA_Handle);
    const uint32_t written = BUF_LEN - ndtr;
    const uint32_t frame = written / NCH;
    const uint32_t last = (frame == 0U) ? (FRAMES - 1U) : (frame - 1U);
    return buf[last * NCH + ch];
}

/* ---------- Stream ---------- */

AdcAcq::Result AdcAcq::startStream(int ch, uint32_t periodMs)
{
    if ((ch != ALL && (ch < 0 || ch >= NCH)) ||
        periodMs < STREAM_MIN_MS || periodMs > STREAM_MAX_MS) {
        return Result::Range;
    }
    streamCh = ch;
    streamMs = periodMs;
    streamOn = true;
    lastStream = HAL_GetTick();
    return Result::Ok;
}

void AdcAcq::stopStream()
{
    streamOn = false;
}

/* ---------- Bloque para la FFT ---------- */

AdcAcq::Result AdcAcq::startBlock(uint8_t ch, uint16_t n, uint32_t fs)
{
    if (state != State::Idle) {
        return Result::Busy;
    }
    const bool pow2 = (n & (n - 1U)) == 0U;
    if (ch >= NCH || !pow2 || n < BLOCK_MIN || n > BLOCK_MAX || fs < FS_MIN || fs > FS_MAX) {
        return Result::Range;
    }
    blockCh = ch;
    blockN = n;
    blockCount = 0;
    sendIdx = 0;
    setFs(fs);
    blockFsX100 = fsConfigX100();
    state = State::Arming;       // la próxima mitad del buffer puede tener muestras con la fs anterior
    return Result::Ok;
}

void AdcAcq::abortBlock()
{
    state = State::Idle;
    setFs(FS_DEFAULT);
}

/*
 * Se ejecuta en la interrupción del DMA cada vez que se llena una mitad del
 * buffer. Si hay un bloque en curso, copia aquí mismo las muestras del canal
 * pedido: a 20 kHz media vuelta dura 12,8 ms, y si el bucle principal
 * estuviera ocupado (por ejemplo en un escaneo I2C) el DMA podría pisar
 * los datos antes de copiarlos. Copiar 256 valores toma pocos microsegundos.
 */
void AdcAcq::onHalfIsr(bool secondHalf)
{
    const uint32_t now = DWT->CYCCNT;
    if (measSkip) {
        measSkip = false;
    } else {
        halfPeriodCycles = now - lastHalfCycles;   // la resta sin signo funciona aunque CYCCNT dé la vuelta
    }
    lastHalfCycles = now;

    if (state == State::Arming) {
        state = State::Collecting;             // se descarta esta mitad
        return;
    }
    if (state != State::Collecting) {
        return;
    }
    const uint32_t base = secondHalf ? (FRAMES / 2U) : 0U;
    uint16_t count = blockCount;
    for (uint32_t i = 0; i < FRAMES / 2U && count < blockN; ++i) {
        block[count++] = buf[(base + i) * NCH + blockCh];
    }
    blockCount = count;
    if (count >= blockN) {
        state = State::Sending;
    }
}

/*
 * Un bloque de 2048 valores son hasta ~10 KB de texto: no cabe de una vez
 * en la cola de transmisión (4 KB). Se envía por partes, en varias vueltas
 * del bucle, a medida que el USB libera espacio. Mientras tanto app.cpp no
 * procesa comandos nuevos, para que ninguna respuesta se meta a mitad de
 * la línea DATA.
 */
void AdcAcq::sendBlockChunk()
{
    if (!usb.isConfigured()) {
        abortBlock();
        return;
    }
    char chunk[256];
    size_t len = 0;
    const uint16_t startIdx = sendIdx;

    if (sendIdx == 0U) {
        len = static_cast<size_t>(std::snprintf(chunk, sizeof(chunk), "DATA %u %lu.%02lu",
                                                static_cast<unsigned>(blockN),
                                                static_cast<unsigned long>(blockFsX100 / 100U),
                                                static_cast<unsigned long>(blockFsX100 % 100U)));
    }
    while (sendIdx < blockN && len < sizeof(chunk) - 8U) {
        len += static_cast<size_t>(std::snprintf(chunk + len, sizeof(chunk) - len, " %u",
                                                 static_cast<unsigned>(block[sendIdx])));
        ++sendIdx;
    }
    const bool last = (sendIdx >= blockN);
    if (last) {
        chunk[len++] = '\n';
    }

    if (usb.txFree() < len) {
        // No cabe todavía: se deshace este trozo y se reintenta en la próxima vuelta
        sendIdx = startIdx;
        return;
    }
    usb.write(reinterpret_cast<const uint8_t *>(chunk), len);
    if (last) {
        state = State::Idle;
        setFs(FS_DEFAULT);
    }
}

/* ---------- Bucle principal ---------- */

void AdcAcq::poll()
{
    if (restartPending) {
        // Error del ADC o del DMA (por ejemplo overrun): se reinicia la adquisición
        restartPending = false;
        ++errors;
        HAL_ADC_Stop_DMA(&hadc1);
        HAL_ADC_Start_DMA(&hadc1, reinterpret_cast<uint32_t *>(buf), BUF_LEN);
    }

    if (state == State::Sending) {
        sendBlockChunk();
        return;                                // el stream espera a que termine el bloque
    }

    if (streamOn && state == State::Idle) {
        const uint32_t now = HAL_GetTick();
        if (now - lastStream >= streamMs) {
            lastStream += streamMs;
            if (now - lastStream >= streamMs) {
                lastStream = now;              // si se atrasó mucho, no intentar recuperar
            }
            if (streamCh == ALL) {
                usb.printf("ADC ALL %u %u %u\n", latest(0), latest(1), latest(2));
            } else {
                const uint16_t raw = latest(static_cast<uint8_t>(streamCh));
                const uint32_t mv = rawToMv(raw);
                usb.printf("ADC %d %u %lu.%03lu\n", streamCh, raw,
                           static_cast<unsigned long>(mv / 1000U), static_cast<unsigned long>(mv % 1000U));
            }
        }
    }
}

/* ---------- Callbacks de HAL (únicos en el proyecto) ---------- */

extern "C" void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        adc.onHalfIsr(false);
    }
}

extern "C" void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        adc.onHalfIsr(true);
    }
}

extern "C" void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        adc.onErrorIsr();
    }
}
