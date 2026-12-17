#ifndef TEST_PGMSPACE_H
#define TEST_PGMSPACE_H
#include <stdint.h>
#include <string.h>
#include <stdio.h>
typedef char prog_char;
typedef const char *PGM_P;
#define PROGMEM
#define PSTR(s) (s)
#define pgm_read_byte(p) (*(const unsigned char *)(p))
#define pgm_read_word(p) (*(const uint16_t *)(p))
#define memcpy_P memcpy
#define memcmp_P memcmp
#define strcpy_P strcpy
#define strncpy_P strncpy
#define strncmp_P strncmp
#define strlen_P strlen
#define sprintf_P sprintf
#define snprintf_P snprintf
#define printf_P printf
#endif
