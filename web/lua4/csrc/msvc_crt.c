/*
** msvc_crt.c -- the parts of the game's C runtime that Lua 4.0 can show.
**
** The game links Lua 4.0 against the Xbox XDK's C runtime, an MSVC 7.x CRT, and
** scripts can see three of its behaviours. Each one was measured on the game's own
** VM through DAH_LUA_SELFTEST (docs/lua-vm-validation.md):
**
**   number -> text   sprintf %e %f %g (tostring, .., format). Digits come from a
**                    17-significant-digit mantissa that is then rounded half-up to
**                    the precision asked for (so %.16g can differ from a correctly
**                    rounded printf in the last digit: 4.0% of a 4,000-value sweep,
**                    all reproduced by this file); exponents have at least three
**                    digits (1e+020); infinities and NaNs print as 1.#INF, -1.#IND,
**                    1.#QNAN, run through the same rounding (%.3f of inf is 1.#IO);
**                    a zero prints without its sign (-0 is "0").
**   text -> number   strtod: decimal only -- no hex, no inf/nan -- and 'd'/'D' is
**                    accepted as the exponent letter (tonumber("1d5") is 100000).
**   number -> int    _ftol (0x139AF0): truncate to 64 bits, keep the low 32 bits; a
**                    NaN or anything outside +-2^63 gives 0. lua_getn alone uses SSE
**                    cvttss2si, which gives INT_MIN out of range.
**
** The formatting reproduces the structure of that CRT: a mantissa string and a
** decimal-point position (_fltout), rounding by the first dropped character
** (_fptostr), and the %e / %f / %g layouts (_cftoe, _cftof, _cftog). Only the
** conversions lstrlib.c and lua_number2str produce are handled: one directive per
** call, flags - + space # 0, width and precision as digits.
*/
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "msvc_crt.h"

/* ---- _fltout: sign, mantissa digits, decimal point position ---- */

typedef struct {
  int neg;
  int decpt;            /* the value is 0.MANT * 10^decpt */
  char mant[24];
} Flt;

static void fltout (double x, Flt *f) {
  f->neg = signbit(x) != 0;
  if (isinf(x)) { strcpy(f->mant, "1#INF"); f->decpt = 1; return; }
  if (isnan(x)) {
    uint64_t b; memcpy(&b, &x, 8);
    /* the x87 "indefinite" is the negative quiet NaN with an empty payload */
    if (!(b & 0x0008000000000000ull)) strcpy(f->mant, "1#SNAN");
    else if (f->neg && (b & 0x0007FFFFFFFFFFFFull) == 0) strcpy(f->mant, "1#IND");
    else strcpy(f->mant, "1#QNAN");
    f->decpt = 1;
    return;
  }
  if (x == 0) {                        /* measured: the sign of a zero is not shown */
    f->neg = 0; strcpy(f->mant, "0"); f->decpt = 0; return;
  }
  {
    char t[40];          /* d.dddddddddddddddde+X : 17 significant digits */
    int i, n = 0;
    snprintf(t, sizeof t, "%.16e", fabs(x));
    for (i = 0; t[i] && t[i] != 'e'; i++)
      if (t[i] != '.') f->mant[n++] = t[i];
    while (n > 1 && f->mant[n-1] == '0') n--;
    f->mant[n] = '\0';
    f->decpt = atoi(t + i + 1) + 1;
  }
}

/* ---- _fptostr: `digits' characters of the mantissa, rounded half-up ---- */

static void fptostr (char *buf, int digits, Flt *f) {
  const char *m = f->mant;
  char *p = buf;
  int d = digits;
  *p++ = '0';                          /* room for a carry */
  while (d > 0) { *p++ = *m ? *m++ : '0'; d--; }
  *p = '\0';
  if (d >= 0 && *m >= '5') {           /* digits < 0: the rounding digit is not shown */
    p--;
    while (*p == '9') *p-- = '0';
    *p += 1;
  }
  if (*buf == '1') f->decpt++;
  else memmove(buf, buf + 1, strlen(buf + 1) + 1);
}

/* ---- layouts ---- */

static int expo (char *p, int caps, Flt *f) {       /* "e+000", returns length */
  int e = (f->mant[0] != '0') ? f->decpt - 1 : 0;
  p[0] = caps ? 'E' : 'e';
  p[1] = e < 0 ? '-' : '+';
  if (e < 0) e = -e;
  p[2] = (char)('0' + e / 100 % 10);
  p[3] = (char)('0' + e / 10 % 10);
  p[4] = (char)('0' + e % 10);
  p[5] = '\0';
  return 5;
}

/* d.ddd e+XXX from the rounded digits r (ndec decimals) */
static void lay_e (char *out, const char *r, int ndec, int caps, int alt, Flt *f) {
  char *p = out;
  int i;
  *p++ = r[0];
  if (ndec > 0 || alt) *p++ = '.';
  for (i = 1; i <= ndec; i++) *p++ = r[i] ? r[i] : '0';
  expo(p, caps, f);
}

/* ddd.ddd from the rounded digits r, which hold decpt + ndec characters */
static void lay_f (char *out, const char *r, int ndec, int alt, Flt *f) {
  char *p = out;
  int i, k = 0;
  if (f->decpt <= 0) *p++ = '0';
  else for (i = 0; i < f->decpt; i++) *p++ = r[k] ? r[k++] : '0';
  if (ndec > 0 || alt) *p++ = '.';
  for (i = 0; i < ndec; i++) {
    if (f->decpt < 0 && i < -f->decpt) *p++ = '0';
    else *p++ = r[k] ? r[k++] : '0';
  }
  *p = '\0';
}

/* _cropzeros: drop trailing zeros of the mantissa part, and a bare '.' */
static void cropzeros (char *s) {
  char *dot = strchr(s, '.'), *end, *e;
  if (!dot) return;
  e = dot; while (*e && *e != 'e' && *e != 'E') e++;
  end = e;
  while (end > dot + 1 && end[-1] == '0') end--;
  if (end == dot + 1) end = dot;
  memmove(end, e, strlen(e) + 1);
}

/* one floating-point conversion, without sign or padding */
static void cfltcvt (double x, char conv, int prec, int alt, Flt *f, char *out) {
  char r[512];
  int caps = (conv == 'E' || conv == 'G');
  fltout(x, f);
  if (prec < 0) prec = 6;
  if (conv == 'e' || conv == 'E') {
    fptostr(r, prec + 1, f);
    lay_e(out, r, prec, caps, alt, f);
  }
  else if (conv == 'f') {
    fptostr(r, prec + f->decpt, f);
    lay_f(out, r, prec, alt, f);
  }
  else {                                        /* g, G */
    int mag;
    if (prec == 0) prec = 1;
    fptostr(r, prec, f);
    mag = f->decpt - 1;
    if (mag < -4 || mag >= prec) lay_e(out, r, prec - 1, caps, alt, f);
    else lay_f(out, r, prec - f->decpt, alt, f);
    if (!alt) cropzeros(out);
  }
}

static int fmt_double (char *buf, const char *flags, int width, int prec,
                       char conv, double x) {
  char body[512];
  Flt f;
  const char *sign;
  int len, pad, left = strchr(flags, '-') != NULL;
  int zero = strchr(flags, '0') != NULL && !left;
  char *p = buf;
  cfltcvt(x, conv, prec, strchr(flags, '#') != NULL, &f, body);
  sign = f.neg ? "-" : strchr(flags, '+') ? "+" : strchr(flags, ' ') ? " " : "";
  len = (int)(strlen(sign) + strlen(body));
  pad = width > len ? width - len : 0;
  if (!left && !zero) { memset(p, ' ', pad); p += pad; }
  p += sprintf(p, "%s", sign);
  if (zero) { memset(p, '0', pad); p += pad; }
  p += sprintf(p, "%s", body);
  if (left) { memset(p, ' ', pad); p += pad; }
  *p = '\0';
  return (int)(p - buf);
}

int msvc_sprintf (char *buf, const char *fmt, ...) {
  va_list ap;
  char *out = buf;
  const char *p = fmt;
  va_start(ap, fmt);
  while (*p) {
    char flags[8], sub[32];
    int nf = 0, width = 0, prec = -1;
    const char *start = p;
    if (*p != '%') { *out++ = *p++; continue; }
    p++;
    if (*p == '%') { *out++ = '%'; p++; continue; }
    while (*p && strchr("-+ #0", *p) && nf < 7) flags[nf++] = *p++;
    flags[nf] = '\0';
    while (*p >= '0' && *p <= '9') width = width * 10 + (*p++ - '0');
    if (*p == '.') { prec = 0; p++; while (*p >= '0' && *p <= '9') prec = prec * 10 + (*p++ - '0'); }
    switch (*p) {
      case 'e': case 'E': case 'f': case 'g': case 'G':
        out += fmt_double(out, flags, width, prec, *p, va_arg(ap, double));
        break;
      default: {                                /* the rest: as any printf */
        size_t n = (size_t)(p - start + 1);
        if (n >= sizeof sub) n = sizeof sub - 1;
        memcpy(sub, start, n); sub[n] = '\0';
        if (*p == 's') out += sprintf(out, sub, va_arg(ap, const char *));
        else if (strchr("ouxX", *p)) out += sprintf(out, sub, va_arg(ap, unsigned int));
        else out += sprintf(out, sub, va_arg(ap, int));      /* d i c */
      }
    }
    if (*p) p++;
  }
  *out = '\0';
  va_end(ap);
  return (int)(out - buf);
}

/* ---- strtod ---- */

double msvc_strtod (const char *s, char **endptr) {
  const char *p = s, *num, *mant_end;
  char tmp[512];
  size_t n;
  int digits = 0;
  while (*p == ' ' || (*p >= '\t' && *p <= '\r')) p++;
  num = p;
  if (*p == '+' || *p == '-') p++;
  while (*p >= '0' && *p <= '9') { p++; digits++; }
  if (*p == '.') { p++; while (*p >= '0' && *p <= '9') { p++; digits++; } }
  if (!digits) { if (endptr) *endptr = (char *)s; return 0; }
  mant_end = p;
  if (*p == 'e' || *p == 'E' || *p == 'd' || *p == 'D') {
    const char *q = p + 1;
    if (*q == '+' || *q == '-') q++;
    if (*q >= '0' && *q <= '9') { while (*q >= '0' && *q <= '9') q++; p = q; }
  }
  n = (size_t)(p - num);
  if (n >= sizeof tmp) n = sizeof tmp - 1;   /* longer than any number a script holds */
  memcpy(tmp, num, n); tmp[n] = '\0';
  if (p > mant_end) tmp[mant_end - num] = 'e';
  if (endptr) *endptr = (char *)p;
  return strtod(tmp, NULL);
}

/* ---- float -> int ---- */

int msvc_ftol (double x) {                     /* _ftol, 0x139AF0 */
  int64_t v = (x == x && fabs(x) < 9223372036854775808.0) ? (int64_t)x : INT64_MIN;
  return (int)(uint32_t)(uint64_t)v;
}

int msvc_cvttss2si (double x) {                /* SSE, 32 bits */
  float f = (float)x;
  return (f == f && f > -2147483904.0f && f < 2147483648.0f) ? (int)f : INT32_MIN;
}
