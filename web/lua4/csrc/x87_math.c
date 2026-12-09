/*
** x87_math.c -- Lua 4.0's math library as the game computes it.
**
** The game runs lmathlib on the x87 with control word 0x003F: precision control
** 24 bits, round to nearest, all exceptions masked. Under it FADD, FSUB, FMUL, FDIV
** and FSQRT round their result to a 24-bit significand; the transcendentals (FSIN,
** FCOS, FPTAN, FPATAN, FYL2X, F2XM1) and FSCALE/FRNDINT do not. The CRT's asin,
** acos and pow keep the caller's precision bits (0x13F551: (cw & 0x300) | 0x7F), so
** they run at 24 bits too. Each function below follows the game's instructions,
** read from the XBE (addresses beside each one), op by op.
**
** The reference is the recompiled game (tools/lua4_native_harness/run.sh), whose
** x87 is xboxrecomp's model (MIT, templates/runtime/recomp_types.h): registers
** held as doubles, PC rounding as recomp_fp_round24, FSIN/FCOS with the hardware's
** 66-bit pi, FPATAN/FYL2X/F2XM1 through libm. The same model is used here, so the
** two agree bit for bit; the console's 64-bit registers can differ from it when a
** result lies within a rounding of a float midpoint.
**
** Not modelled: the CRT's error reporting (errno, matherr), which scripts cannot see.
*/
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "msvc_crt.h"

/* the constants, as the game holds them */
#define RAD_F   ((double)0.01745329238474369f)  /* [0x225C1C] float, sin/cos/tan/rad */
#define DEG_F   ((double)57.295780181884766f)   /* [0x23EC00] float, deg */
#define DEG_D   57.29577791868204               /* [0x23EBF8] double, asin/acos/atan/atan2 */
#define X_LN2   0.69314718055994530942          /* fldln2 */
#define X_LG2   0.30102999566398119521          /* fldlg2 */
#define X_L2E   1.44269504088896340736          /* fldl2e */
#define X_PI    3.14159265358979323846          /* fldpi */

static double nan_indefinite (void) {           /* the x87's default NaN */
  uint64_t b = 0xFFF8000000000000ull;
  double d; memcpy(&d, &b, 8);
  return d;
}

/* precision control 24: round the significand, keep the exponent range */
static double r24 (double x) {
  double ax = fabs(x);
  int e;
  if ((ax <= 3.4028234663852886e38 && ax >= 1.1754943508222875e-38) || ax == 0.0
      || x != x || isinf(x))
    return (double)(float)x;
  x = frexp(x, &e);
  return ldexp((double)(float)x, e);
}

/* FSIN, FCOS, FPTAN: reduction by a 66-bit pi, as the hardware does */
#define PI66_D 1.2874146789751208e-21            /* 0x1.8518e2da2e893p-70 */
static int trig_in_range (double x) { return !(isfinite(x) && fabs(x) >= 0x1p63); }
static void sincos66 (double x, double *s, double *c) {
  double e = x * PI66_D, se, v, sx = sin(x), cx = cos(x);
  if (fabs(e) < 1.4901161193847656e-08) { se = e; v = 0.0; }
  else { double h = sin(0.5 * e); se = sin(e); v = 2.0 * h * h; }
  *s = sx + (cx * se - sx * v);
  *c = cx - (sx * se + cx * v);
}
static int reduces (double x) { return isfinite(x) && fabs(x) > 0.78539816339744830962; }
static double fsin (double x) {
  double s, c;
  if (!trig_in_range(x)) return x;
  if (!reduces(x)) return sin(x);
  sincos66(x, &s, &c); return s;
}
static double fcos (double x) {
  double s, c;
  if (!trig_in_range(x)) return x;
  if (!reduces(x)) return cos(x);
  sincos66(x, &s, &c); return c;
}
static double fptan (double x) {
  double s, c;
  if (!trig_in_range(x)) return x;
  if (!reduces(x)) return tan(x);
  sincos66(x, &s, &c); return s / c;
}

static double frndint (double v) {               /* round to nearest even */
  double lo, f, r;
  if (!isfinite(v)) return v;
  lo = floor(v); f = v - lo; r = lo;
  if (f > 0.5 || (f == 0.5 && fmod(lo, 2.0) != 0.0)) r = lo + 1.0;
  return r == 0.0 ? copysign(0.0, v) : r;
}

static double fscale (double v, double s) {
  if (isnan(v) || isnan(s)) return v + s;
  if (s == INFINITY) return v == 0.0 ? NAN : copysign(INFINITY, v);
  if (s == -INFINITY) return isinf(v) ? NAN : copysign(0.0, v);
  return scalbn(v, s > 4096 ? 4096 : s < -4096 ? -4096 : (int)s);
}

/* 0x13F53C: 2^t as fld; frndint; fsubr; fxch; fchs; f2xm1; fld1; faddp; fscale */
static double pow2 (double t) {
  double n = frndint(t);
  double d = -r24(n - t);
  double m = expm1(d * X_LN2);                   /* f2xm1 */
  return fscale(r24(1.0 + m), n);
}

/* the CRT's asin (0x13B335) and acos (0x13ACD1); the exponent test is |x| < 1 */
static double crt_asin_acos (double x, int is_acos) {
  if (isnan(x)) return x;
  if (fabs(x) < 1.0) {
    double s = r24(sqrt(r24(r24(1.0 + x) * r24(1.0 - x))));
    return is_acos ? atan2(s, x) : atan2(x, s);
  }
  if (fabs(x) == 1.0) {
    if (is_acos) return x > 0 ? 0.0 : X_PI;
    return copysign(1.5707963267948966, x);     /* [0x259A5A], 80-bit pi/2 */
  }
  return nan_indefinite();
}

/* 1 if y is an odd integer, 2 if even, 0 if not an integer (0x13B79D) */
static int int_parity (double y) {
  double h;
  if (frndint(y) != y) return 0;
  h = r24(y * 0.5);
  return frndint(h) == h ? 2 : 1;
}

/* the CRT's pow (0x13B5D8); x87 pow is 2^(y * log2 x) */
static double crt_pow (double x, double y) {
  int par;
  if (isnan(x) || isnan(y)) return x + y;
  if (isinf(x) || isinf(y)) return pow(x, y);   /* 0x13FD38's table: C99's cases */
  if (x == 0.0) {
    if (y == 0.0) return 1.0;
    par = int_parity(y);
    if (y < 0) return (signbit(x) && par == 1) ? -INFINITY : INFINITY;
    return (signbit(x) && par == 1) ? -0.0 : 0.0;
  }
  if (x < 0) {
    par = int_parity(y);
    if (par == 0) return nan_indefinite();
    x = -x;
    return par == 1 ? -pow2(y * log2(x)) : pow2(y * log2(x));
  }
  return pow2(y * log2(x));
}

/* the CRT's fmod (0x13B596): the two-argument dispatcher 0x13F85C classifies both
** arguments with FXAM (0x13F383, table 0x259A6C) and jumps through the table at
** 0x2597E0, entry 4 * class(x) + class(y), classes normal, zero, NaN, inf. Only
** normal/normal reaches FPREM (exact, the sign of x). A zero x gives +0 (FLDZ),
** a zero or infinite y gives the indefinite NaN, a NaN propagates through FADD.
** The recompiled game gets two of these wrong: 0x13F420 and 0x13F4C2 are not in
** its dispatch table, so the jump falls through with y still on the stack and
** mod(0, y) returns y, mod(x, 0) returns 0 ("[ICALL] Failed to resolve VA").
** This follows the CRT, not that. */
static double crt_fmod (double x, double y) {
  if (isnan(x) || isnan(y)) return x + y;
  if (isinf(x) || isinf(y) || y == 0.0) return nan_indefinite();
  if (x == 0.0) return 0.0;
  return fmod(x, y);
}

/* ---- the lmathlib functions, from their argument (a float) to the result ---- */

double x87_sin (double a) { return fsin(r24(a * RAD_F)); }       /* 0x192DA0 */
double x87_cos (double a) { return fcos(r24(a * RAD_F)); }       /* 0x192DD0 */
double x87_tan (double a) { return fptan(r24(a * RAD_F)); }      /* 0x192E00 */
double x87_asin (double a) { return r24(crt_asin_acos(a, 0) * DEG_D); }   /* 0x192E30 */
double x87_acos (double a) { return r24(crt_asin_acos(a, 1) * DEG_D); }   /* 0x192E60 */
double x87_atan (double a) { return r24(atan2(a, 1.0) * DEG_D); }         /* 0x192E90 */
double x87_atan2 (double a, double b) { return r24(atan2(a, b) * DEG_D); } /* 0x192EC0 */
double x87_sqrt (double a) { return r24(sqrt(a)); }               /* 0x192FB0 */
double x87_pow (double a, double b) { return crt_pow(a, b); }     /* 0x192FE0 */
double x87_mod (double a, double b) { return crt_fmod(a, b); }    /* 0x192F70 */
double x87_log (double a) { return X_LN2 * log2(a); }             /* 0x193020 */
double x87_log10 (double a) { return X_LG2 * log2(a); }           /* 0x193050 */
double x87_exp (double a) {                                       /* 0x193080, inline */
  double t = r24(a * X_L2E);
  double n = frndint(t);
  double m = expm1(r24(t - n) * X_LN2);
  return fscale(r24(1.0 + m), n);
}
double x87_deg (double a) { return r24(a * DEG_F); }              /* 0x1930C0 */
double x87_rad (double a) { return r24(a * RAD_F); }              /* 0x1930F0 */
