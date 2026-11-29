/* Small JSON writers for the screen and bmstat. */
#ifndef JSONFMT_H
#define JSONFMT_H

#include <stddef.h>

/* A number with `prec` decimals, or null if it is NaN or infinite (a sensor
 * fault must not make the whole document invalid). */
void json_num(char *out, size_t len, double v, int prec);
/* A quoted string with ", \ and control characters escaped. */
void json_str(char *out, size_t len, const char *s);

#endif
