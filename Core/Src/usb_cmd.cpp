/**
 * usb_cmd.cpp
 * Intérprete de comandos. En esta etapa solo PING y VER; los demás módulos
 * (OUT, PWM, PCF, I2C, ADC) se agregan como nuevas filas de la tabla.
 */
#include "usb_cmd.h"
#include "usb_link.h"

#include <cctype>
#include <cstring>

namespace {

constexpr int MAX_TOKENS = 8;

using Handler = void (*)(int argc, char **argv);

struct Command {
    const char *name;   // primera palabra del comando
    Handler     fn;
};

/* ---------- Manejadores ---------- */

// PING -> OK PONG
void cmdPing(int argc, char **)
{
    if (argc != 1) {
        usb.write("ERR ARGS\n");
        return;
    }
    usb.write("OK PONG\n");
}

// VER -> OK ESTACION_ADQ 0.1   (ampliación: la GUI identifica el equipo al conectar)
void cmdVer(int argc, char **)
{
    if (argc != 1) {
        usb.write("ERR ARGS\n");
        return;
    }
    usb.write("OK ESTACION_ADQ 0.1\n");
}

const Command table[] = {
    {"PING", cmdPing},
    {"VER",  cmdVer},
};

/*
 * Separa la línea en palabras, en el mismo arreglo (pone '\0' en los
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
        if (std::strcmp(argv[0], c.name) == 0) {
            c.fn(argc, argv);
            return;
        }
    }
    usb.write("ERR UNKNOWN_CMD\n");
}
