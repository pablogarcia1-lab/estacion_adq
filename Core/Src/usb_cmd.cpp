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
bool parsePercent(const char *s, uint16_t &permille)
{
    uint32_t ent = 0;
    uint32_t dec = 0;
    const char *p = s;
    if (!std::isdigit(static_cast<unsigned char>(*p))) {
        return false;
    }
    while (std::isdigit(static_cast<unsigned char>(*p))) {
        ent = ent * 10U + static_cast<uint32_t>(*p - '0');
        if (ent > 100U) {
            return false;
        }
        ++p;
    }
    if (*p == '.') {
        ++p;
        if (!std::isdigit(static_cast<unsigned char>(*p))) {
            return false;
        }
        dec = static_cast<uint32_t>(*p - '0');
        ++p;
    }
    if (*p != '\0') {
        return false;
    }
    const uint32_t v = ent * 10U + dec;
    if (v > 1000U) {
        return false;
    }
    permille = static_cast<uint16_t>(v);
    return true;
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
    usb.write("OK ESTACION_ADQ 0.2\n");
}

/* ---------- OUT ----------
 * OUT <1|2> ON|OFF|TOGGLE|GET   -> OK <n> ON|OFF
 * OUT GET                       -> OK 1 ON|OFF 2 ON|OFF
 */
const char *onOff(bool v) { return v ? "ON" : "OFF"; }

void cmdOut(int argc, char **argv)
{
    if (argc == 2 && eq(argv[1], "GET")) {
        usb.printf("OK 1 %s 2 %s\n", onOff(out1.get()), onOff(out2.get()));
        return;
    }
    if (argc != 3) { usb.write("ERR ARGS\n"); return; }

    uint32_t n;
    if (!parseU32(argv[1], n)) { usb.write("ERR VALUE\n"); return; }
    DigitalOut *o = out_get(n);
    if (o == nullptr) { usb.write("ERR CHANNEL\n"); return; }

    if (eq(argv[2], "ON"))           { o->set(true); }
    else if (eq(argv[2], "OFF"))     { o->set(false); }
    else if (eq(argv[2], "TOGGLE"))  { o->toggle(); }
    else if (!eq(argv[2], "GET"))    { usb.write("ERR ARGS\n"); return; }

    usb.printf("OK %lu %s\n", static_cast<unsigned long>(n), onOff(o->get()));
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
            if (!parsePercent(argv[i + 1], duty)) { usb.write("ERR RANGE\n"); return; }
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

const Command table[] = {
    {"PING",  cmdPing},
    {"VER",   cmdVer},
    {"OUT",   cmdOut},
    {"PWM",   cmdPwm},
    {"SERVO", cmdServo},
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
