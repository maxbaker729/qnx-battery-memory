#include "jsonfmt.h"

#include <math.h>
#include <stdio.h>

void json_num(char *out, size_t len, double v, int prec) {
    if (!isfinite(v)) snprintf(out, len, "null");
    else snprintf(out, len, "%.*f", prec, v);
}

void json_str(char *out, size_t len, const char *s) {
    size_t n = 0;
    if (len < 3) { if (len) out[0] = 0; return; }
    out[n++] = '"';
    for (; *s && n + 7 < len; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { out[n++] = '\\'; out[n++] = (char)c; }
        else if (c == '\n') { out[n++] = '\\'; out[n++] = 'n'; }
        else if (c < 0x20) n += (size_t)snprintf(out + n, len - n, "\\u%04x", c);
        else out[n++] = (char)c;
    }
    out[n++] = '"';
    out[n] = 0;
}
