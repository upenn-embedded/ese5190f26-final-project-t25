#ifndef TEST_PGM_H
#define TEST_PGM_H
#define PGM_P const char *
#define PSTR(text) (text)
#define PROGMEM
#define pgm_read_byte(p) (*(const unsigned char *)(p))
#endif
