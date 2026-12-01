/**
 * usb_cmd.cpp
 * Intérprete de comandos. Cada comando es una fila de la tabla y una función
 * manejadora. Los manejadores validan todo antes de tocar el hardware y
 * responden con "OK ..." o "ERR <motivo>".
 *
 * Motivos de error:
 *   UNKNOWN_CMD  el comando no existe
 *   ARGS         cantidad o forma de argumentos incorrecta
 *   VALUE        un número mal escrito
 *   RANGE        un número fuera del rango permitido
 *   CHANNEL      canal o salida que no existe
 */
#include "usb_cmd.h"
#include "usb_link.h"
#include "gpio_out.h"
#include "pwm.h"
#include "pwm_meas.h"
#include "servo.h"
#include "i2c.h"
#include "i2c_bus.h"
#include "pcf8574.h"
#include "led_seq.h"
#include "adc_acq.h"
#include "ssd1306.h"

#include <cctype>
#include <cstdlib>
#include <cstring>

namespace {

constexpr int MAX_TOKENS = 8;

using Handler = void (*)(int argc, char **argv);

struct Command {
    const char *name;
    Handler     fn;
};

/* ---------- Utilidades de conversión ---------- */

bool eq(const char *a, const char *b) { return std::strcmp(a, b) == 0; }

// Entero sin signo en decimal o hexadecimal (0x...). Falla si sobra texto.
bool parseU32(const char *s, uint32_t &out)
{
    if (s == nullptr || *s == '\0' || *s == '-') {
        return false;
    }
    char *end = nullptr;
    const unsigned long v = std::strtoul(s, &end, 0);
    if (*end != '\0') {
        return false;
    }
    out = static_cast<uint32_t>(v);
    return true;
}

// Porcentaje con hasta un decimal ("50", "12.5") -> por mil (500, 125)
enum class Parse : uint8_t { Ok, Value, Range };

Parse parsePercent(const char *s, uint16_t &permille)
{
    uint32_t ent = 0;
    uint32_t dec = 0;
    const char *p = s;
    if (!std::isdigit(static_cast<unsigned char>(*p))) {
        return Parse::Value;
    }
    while (std::isdigit(static_cast<unsigned char>(*p))) {
        ent = ent * 10U + static_cast<uint32_t>(*p - '0');
        if (ent > 1000U) {
            return Parse::Range;
        }
        ++p;
    }
    if (*p == '.') {
        ++p;
        if (!std::isdigit(static_cast<unsigned char>(*p))) {
            return Parse::Value;
        }
        dec = static_cast<uint32_t>(*p - '0');
        ++p;
    }
    if (*p != '\0') {
        return Parse::Value;
    }
    const uint32_t v = ent * 10U + dec;
    if (v > 1000U) {
        return Parse::Range;
    }
    permille = static_cast<uint16_t>(v);
    return Parse::Ok;
}

/* ---------- PING / VER ---------- */

void cmdPing(int argc, char **)
{
    if (argc != 1) { usb.write("ERR ARGS\n"); return; }
    usb.write("OK PONG\n");
}

void cmdVer(int argc, char **)
{
    if (argc != 1) { usb.write("ERR ARGS\n"); return; }
    usb.write("OK ESTACION_ADQ 0.7\n");
}

/* ---------- OUT ----------
 * OUT <1|2> ON|OFF|TOGGLE|GET   -> OK <n> ON|OFF|BLINK
 * OUT <1|2> BLINK [ms]          -> OK <n> BLINK   (ampliación: alterna sola cada ms, 50..5000, por defecto 500)
 * OUT GET                       -> OK 1 <estado> 2 <estado>
 * ON, OFF y TOGGLE cancelan el parpadeo.
 */
const char *onOff(bool v) { return v ? "ON" : "OFF"; }

const char *outState(const DigitalOut &o) { return o.isBlinking() ? "BLINK" : onOff(o.get()); }

void cmdOut(int argc, char **argv)
{
    if (argc == 2 && eq(argv[1], "GET")) {
        usb.printf("OK 1 %s 2 %s\n", outState(out1), outState(out2));
        return;
    }
    if (argc != 3 && !(argc == 4 && eq(argv[2], "BLINK"))) { usb.write("ERR ARGS\n"); return; }

    uint32_t n;
    if (!parseU32(argv[1], n)) { usb.write("ERR VALUE\n"); return; }
    DigitalOut *o = out_get(n);
    if (o == nullptr) { usb.write("ERR CHANNEL\n"); return; }

    if (eq(argv[2], "ON"))           { o->set(true); }
    else if (eq(argv[2], "OFF"))     { o->set(false); }
    else if (eq(argv[2], "TOGGLE"))  { o->toggle(); }
    else if (eq(argv[2], "BLINK")) {
        uint32_t ms = 500;
        if (argc == 4 && !parseU32(argv[3], ms)) { usb.write("ERR VALUE\n"); return; }
        if (ms < DigitalOut::BLINK_MIN_MS || ms > DigitalOut::BLINK_MAX_MS) { usb.write("ERR RANGE\n"); return; }
        o->blink(ms);
    }
    else if (!eq(argv[2], "GET"))    { usb.write("ERR ARGS\n"); return; }

    usb.printf("OK %lu %s\n", static_cast<unsigned long>(n), outState(*o));
}

/* ---------- PWM ----------
 * PWM <1|2> FREQ <hz> [DUTY <pct>]   (en cualquier orden, uno o los dos)
 * PWM <1|2> GET
 *     -> OK <ch> FREQ <hz con 1 decimal> DUTY <% con 1 decimal>   (valores reales)
 * PWM MEAS
 *     -> OK MEAS FREQ <hz> DUTY <%>   o   OK MEAS NOSIGNAL HIGH|LOW
 */
void reportPwm(unsigned ch, const PwmChannel &p)
{
    const uint32_t f = p.freqX10();
    const uint32_t d = p.dutyPermille();
    usb.printf("OK %u FREQ %lu.%lu DUTY %lu.%lu\n", ch,
               static_cast<unsigned long>(f / 10U), static_cast<unsigned long>(f % 10U),
               static_cast<unsigned long>(d / 10U), static_cast<unsigned long>(d % 10U));
}

void reportMeas()
{
    const PwmReading r = pwmMeter.read();
    if (!r.signal) {
        usb.printf("OK MEAS NOSIGNAL %s\n", r.levelHigh ? "HIGH" : "LOW");
        return;
    }
    // Contador a 1 MHz: f = 1 000 000 / período. Se calcula x10 para tener un decimal.
    const uint32_t f10 = (10000000U + r.periodUs / 2U) / r.periodUs;
    const uint32_t d10 = (r.highUs * 1000U + r.periodUs / 2U) / r.periodUs;
    usb.printf("OK MEAS FREQ %lu.%lu DUTY %lu.%lu\n",
               static_cast<unsigned long>(f10 / 10U), static_cast<unsigned long>(f10 % 10U),
               static_cast<unsigned long>(d10 / 10U), static_cast<unsigned long>(d10 % 10U));
}

void cmdPwm(int argc, char **argv)
{
    if (argc == 2 && eq(argv[1], "MEAS")) {
        reportMeas();
        return;
    }
    if (argc < 3) { usb.write("ERR ARGS\n"); return; }

    uint32_t ch;
    if (!parseU32(argv[1], ch)) { usb.write("ERR VALUE\n"); return; }
    PwmChannel *p = pwm_get(ch);
    if (p == nullptr) { usb.write("ERR CHANNEL\n"); return; }

    if (argc == 3 && eq(argv[2], "GET")) {
        reportPwm(ch, *p);
        return;
    }

    // Pares clave-valor. Se valida todo antes de aplicar nada.
    bool hasFreq = false, hasDuty = false;
    uint32_t freq = 0;
    uint16_t duty = 0;
    if ((argc - 2) % 2 != 0) { usb.write("ERR ARGS\n"); return; }
    for (int i = 2; i < argc; i += 2) {
        if (eq(argv[i], "FREQ") && !hasFreq) {
            if (!parseU32(argv[i + 1], freq)) { usb.write("ERR VALUE\n"); return; }
            if (freq < PwmChannel::FREQ_MIN_HZ || freq > PwmChannel::FREQ_MAX_HZ) {
                usb.write("ERR RANGE\n");
                return;
            }
            hasFreq = true;
        } else if (eq(argv[i], "DUTY") && !hasDuty) {
            const Parse pr = parsePercent(argv[i + 1], duty);
            if (pr == Parse::Value) { usb.write("ERR VALUE\n"); return; }
            if (pr == Parse::Range) { usb.write("ERR RANGE\n"); return; }
            hasDuty = true;
        } else {
            usb.write("ERR ARGS\n");
            return;
        }
    }

    if (ch == 2U) {
        servo.detach();          // el PWM 2 deja de ser servo y pasa a uso genérico
    }
    if (hasFreq) { p->setFrequency(freq); }
    if (hasDuty) { p->setDuty(duty); }
    reportPwm(ch, *p);
}

/* ---------- SERVO ----------
 * SERVO <0..180>  -> OK SERVO <grados objetivo>
 * SERVO GET       -> OK SERVO <grados actuales> <grados objetivo>
 */
void cmdServo(int argc, char **argv)
{
    if (argc != 2) { usb.write("ERR ARGS\n"); return; }
    if (eq(argv[1], "GET")) {
        usb.printf("OK SERVO %lu %lu\n", static_cast<unsigned long>(servo.angle()),
                   static_cast<unsigned long>(servo.targetAngle()));
        return;
    }
    uint32_t deg;
    if (!parseU32(argv[1], deg)) { usb.write("ERR VALUE\n"); return; }
    if (!servo.setAngle(deg))    { usb.write("ERR RANGE\n"); return; }
    usb.printf("OK SERVO %lu\n", static_cast<unsigned long>(deg));
}

/* ---------- I2C ----------
 * I2C SCAN [1|2]  -> OK 0x20 0x21 ...   o   OK NONE
 *   bus 1 = I2C1 (PCF8574, por defecto), bus 2 = I2C2 (OLED)
 */
void cmdI2c(int argc, char **argv)
{
    if (argc < 2 || argc > 3 || !eq(argv[1], "SCAN")) { usb.write("ERR ARGS\n"); return; }
    uint32_t bus = 1;
    if (argc == 3 && !parseU32(argv[2], bus)) { usb.write("ERR VALUE\n"); return; }
    I2C_HandleTypeDef *h = (bus == 1U) ? &hi2c1 : (bus == 2U) ? &hi2c2 : nullptr;
    if (h == nullptr) { usb.write("ERR CHANNEL\n"); return; }

    // El bus 2 es el de la OLED: si está mandando la imagen por DMA, se espera
    // a que termine (unos 25 ms como máximo) para no cortar la transferencia.
    if (h == &hi2c2) {
        const uint32_t t0 = HAL_GetTick();
        while (oled.busy() && (HAL_GetTick() - t0) < 50U) {
            oled.poll();
        }
    }

    uint8_t found[16];
    const int n = i2c_scan(h, found, sizeof(found));
    if (n < 0) {
        usb.write("ERR I2C_BUS\n");      // SDA o SCL en 0: sin pull-ups o nada conectado
        return;
    }
    if (n == 0) {
        usb.write("OK NONE\n");
        return;
    }
    char resp[3 + 16 * 5 + 2] = "OK";
    size_t len = 2;
    for (int i = 0; i < n && i < static_cast<int>(sizeof(found)); ++i) {
        static const char hex[] = "0123456789ABCDEF";
        resp[len++] = ' ';
        resp[len++] = '0';
        resp[len++] = 'x';
        resp[len++] = hex[found[i] >> 4];
        resp[len++] = hex[found[i] & 0x0F];
    }
    resp[len++] = '\n';
    resp[len] = '\0';
    usb.write(resp);
}

/* ---------- PCF ----------
 * PCF WR <dir> <byte>  -> OK <dir> <byte escrito>
 * PCF RD <dir>         -> OK <dir> <byte leído>
 *   dir: 0x20..0x27 (PCF8574) o 0x38..0x3F (PCF8574A). Valores en decimal o 0x..
 */
void cmdPcf(int argc, char **argv)
{
    if (argc < 3) { usb.write("ERR ARGS\n"); return; }
    uint32_t addr;
    if (!parseU32(argv[2], addr)) { usb.write("ERR VALUE\n"); return; }
    if (!Pcf8574::validAddress(addr)) { usb.write("ERR RANGE\n"); return; }

    // Los dos expansores conocidos guardan su estado; cualquier otra dirección
    // válida se atiende con un objeto temporal.
    Pcf8574 tmp(&hi2c1, static_cast<uint8_t>(addr));
    Pcf8574 *pcf = (addr == pcfLeds.address()) ? &pcfLeds
                 : (addr == pcfKeys.address()) ? &pcfKeys : &tmp;

    if (eq(argv[1], "WR") && argc == 4) {
        uint32_t v;
        if (!parseU32(argv[3], v)) { usb.write("ERR VALUE\n"); return; }
        if (v > 0xFFU)             { usb.write("ERR RANGE\n"); return; }
        if (pcf == &pcfLeds) {
            ledSeq.pause();        // la escritura manual tiene prioridad sobre la secuencia
        }
        const I2cResult r = pcf->write(static_cast<uint8_t>(v));
        if (r != I2cResult::Ok) { usb.printf("ERR %s\n", i2c_result_text(r)); return; }
        usb.printf("OK 0x%02lX 0x%02lX\n", static_cast<unsigned long>(addr), static_cast<unsigned long>(v));
        return;
    }
    if (eq(argv[1], "RD") && argc == 3) {
        uint8_t v;
        const I2cResult r = pcf->read(v);
        if (r != I2cResult::Ok) { usb.printf("ERR %s\n", i2c_result_text(r)); return; }
        usb.printf("OK 0x%02lX 0x%02X\n", static_cast<unsigned long>(addr), v);
        return;
    }
    usb.write("ERR ARGS\n");
}

/* ---------- SEQ (ampliación: secuencias de LEDs en el PCF 0x20) ----------
 * SEQ <1..7> [periodo_ms 50..2000]  -> OK SEQ <n> <ms>
 * SEQ STOP                          -> OK SEQ STOP
 * SEQ GET                           -> OK SEQ <n> <ms> RUN|STOP
 */
void cmdSeq(int argc, char **argv)
{
    if (argc == 2 && eq(argv[1], "STOP")) {
        ledSeq.stop();
        usb.write("OK SEQ STOP\n");
        return;
    }
    if (argc == 2 && eq(argv[1], "GET")) {
        usb.printf("OK SEQ %u %lu %s\n", ledSeq.sequence(),
                   static_cast<unsigned long>(ledSeq.period()), ledSeq.isRunning() ? "RUN" : "STOP");
        return;
    }
    if (argc != 2 && argc != 3) { usb.write("ERR ARGS\n"); return; }

    uint32_t n;
    uint32_t ms = ledSeq.period();
    if (!parseU32(argv[1], n)) { usb.write("ERR VALUE\n"); return; }
    if (argc == 3 && !parseU32(argv[2], ms)) { usb.write("ERR VALUE\n"); return; }
    if (n < 1U || n > LedSequencer::NUM_SEQ ||
        ms < LedSequencer::PERIOD_MIN || ms > LedSequencer::PERIOD_MAX) {
        usb.write("ERR RANGE\n");
        return;
    }
    const I2cResult r = ledSeq.start(static_cast<uint8_t>(n), ms);
    if (r != I2cResult::Ok) { usb.printf("ERR %s\n", i2c_result_text(r)); return; }
    usb.printf("OK SEQ %lu %lu\n", static_cast<unsigned long>(n), static_cast<unsigned long>(ms));
}

/* ---------- ADC ----------
 * Canales: 0 = PA1 (potenciómetro), 1 = PA4 (LDR), 2 = PA5 (señal de prueba)
 * ADC RD <ch>                    -> OK <raw> <voltios>
 * ADC RD ALL                     -> OK <raw0> <raw1> <raw2>
 * ADC STREAM <ch|ALL> <ms>       -> OK STREAM ...  y luego, cada <ms>:
 *                                   ADC <ch> <raw> <voltios>   o   ADC ALL <r0> <r1> <r2>
 * ADC STOP                       -> OK STOP
 * ADC BLOCK <ch> <N> <fs>        -> OK BLOCK <N> <fs> de inmediato, y cuando el bloque está
 *                                   completo, la línea DATA <N> <fs real> v1 v2 ... vN
 * ADC FS                         -> OK FS <fs programada> <fs medida> <errores>
 */
bool parseAdcCh(const char *s, int &ch)
{
    if (eq(s, "ALL")) {
        ch = AdcAcq::ALL;
        return true;
    }
    uint32_t v;
    if (!parseU32(s, v) || v >= AdcAcq::NCH) {
        return false;
    }
    ch = static_cast<int>(v);
    return true;
}

void printX100(const char *prefix, uint32_t v)
{
    usb.printf("%s%lu.%02lu", prefix, static_cast<unsigned long>(v / 100U), static_cast<unsigned long>(v % 100U));
}

void cmdAdc(int argc, char **argv)
{
    if (argc < 2) { usb.write("ERR ARGS\n"); return; }

    if (eq(argv[1], "RD") && argc == 3) {
        int ch;
        if (!parseAdcCh(argv[2], ch)) { usb.write("ERR CHANNEL\n"); return; }
        if (ch == AdcAcq::ALL) {
            usb.printf("OK %u %u %u\n", adc.latest(0), adc.latest(1), adc.latest(2));
            return;
        }
        const uint16_t raw = adc.latest(static_cast<uint8_t>(ch));
        const uint32_t mv = AdcAcq::rawToMv(raw);
        usb.printf("OK %u %lu.%03lu\n", raw, static_cast<unsigned long>(mv / 1000U),
                   static_cast<unsigned long>(mv % 1000U));
        return;
    }

    if (eq(argv[1], "STREAM") && argc == 4) {
        int ch;
        uint32_t ms;
        if (!parseAdcCh(argv[2], ch)) { usb.write("ERR CHANNEL\n"); return; }
        if (!parseU32(argv[3], ms))   { usb.write("ERR VALUE\n"); return; }
        if (adc.startStream(ch, ms) != AdcAcq::Result::Ok) { usb.write("ERR RANGE\n"); return; }
        usb.printf("OK STREAM %s %lu\n", argv[2], static_cast<unsigned long>(ms));
        return;
    }

    if (eq(argv[1], "STOP") && argc == 2) {
        adc.stopStream();
        adc.abortBlock();
        usb.write("OK STOP\n");
        return;
    }

    if (eq(argv[1], "BLOCK") && argc == 5) {
        int ch;
        uint32_t n, fs;
        if (!parseAdcCh(argv[2], ch) || ch == AdcAcq::ALL) { usb.write("ERR CHANNEL\n"); return; }
        if (!parseU32(argv[3], n) || !parseU32(argv[4], fs)) { usb.write("ERR VALUE\n"); return; }
        const AdcAcq::Result r = adc.startBlock(static_cast<uint8_t>(ch), static_cast<uint16_t>(n > 0xFFFFU ? 0U : n), fs);
        if (r == AdcAcq::Result::Busy)  { usb.write("ERR BUSY\n"); return; }
        if (r == AdcAcq::Result::Range) { usb.write("ERR RANGE\n"); return; }
        /*
         * Se confirma de inmediato. La línea DATA llega después, cuando el bloque
         * está completo, igual que las líneas del stream. Así cada comando tiene
         * su respuesta en orden, aunque mientras tanto se envíen otros comandos.
         */
        usb.printf("OK BLOCK %lu %lu\n", static_cast<unsigned long>(n), static_cast<unsigned long>(fs));
        return;
    }

    if (eq(argv[1], "FS") && argc == 2) {
        printX100("OK FS ", adc.fsConfigX100());
        printX100(" ", adc.fsMeasuredX100());
        usb.printf(" %lu\n", static_cast<unsigned long>(adc.errorCount()));
        return;
    }

    usb.write("ERR ARGS\n");
}

/* ---------- OLED (ampliación) ----------
 * OLED  -> OK OLED ON <dir> <errores>  u  OK OLED OFF <errores>
 * Solo informa el estado: la pantalla se actualiza sola cada 250 ms.
 */
void cmdOled(int argc, char **)
{
    if (argc != 1) { usb.write("ERR ARGS\n"); return; }
    if (oled.ready() || oled.busy()) {
        usb.printf("OK OLED ON 0x%02X %lu\n", oled.address(), static_cast<unsigned long>(oled.errorCount()));
    } else {
        usb.printf("OK OLED OFF %lu\n", static_cast<unsigned long>(oled.errorCount()));
    }
}

const Command table[] = {
    {"PING",  cmdPing},
    {"VER",   cmdVer},
    {"OUT",   cmdOut},
    {"PWM",   cmdPwm},
    {"SERVO", cmdServo},
    {"I2C",   cmdI2c},
    {"PCF",   cmdPcf},
    {"SEQ",   cmdSeq},
    {"ADC",   cmdAdc},
    {"OLED",  cmdOled},
};

/*
 * Separa la línea en palabras sobre el mismo arreglo (pone '\0' en los
 * espacios). Devuelve la cantidad de palabras, o -1 si hay más de max.
 */
int tokenize(char *s, char **argv, int max)
{
    int argc = 0;
    while (*s != '\0') {
        while (*s == ' ' || *s == '\t') {
            ++s;
        }
        if (*s == '\0') {
            break;
        }
        if (argc == max) {
            return -1;
        }
        argv[argc++] = s;
        while (*s != '\0' && *s != ' ' && *s != '\t') {
            ++s;
        }
        if (*s != '\0') {
            *s++ = '\0';
        }
    }
    return argc;
}

} // namespace

void cmd_process(char *line)
{
    // El protocolo no distingue mayúsculas: "ping" y "PING" son iguales.
    for (char *p = line; *p != '\0'; ++p) {
        *p = static_cast<char>(std::toupper(static_cast<unsigned char>(*p)));
    }

    char *argv[MAX_TOKENS];
    const int argc = tokenize(line, argv, MAX_TOKENS);
    if (argc < 0) {
        usb.write("ERR TOO_MANY_ARGS\n");
        return;
    }
    if (argc == 0) {
        return;
    }

    for (const Command &c : table) {
        if (eq(argv[0], c.name)) {
            c.fn(argc, argv);
            return;
        }
    }
    usb.write("ERR UNKNOWN_CMD\n");
}
