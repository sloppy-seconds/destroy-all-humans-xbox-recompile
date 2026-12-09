/* msvc_crt.h -- the game's C runtime behaviours that Lua 4.0 shows (msvc_crt.c,
   x87_math.c) */
#ifndef msvc_crt_h
#define msvc_crt_h
int msvc_sprintf (char *buf, const char *fmt, ...);
double msvc_strtod (const char *s, char **endptr);
int msvc_ftol (double x);
int msvc_cvttss2si (double x);
/* lmathlib as the game computes it, on the x87 at 24-bit precision (x87_math.c) */
double x87_sin (double a);
double x87_cos (double a);
double x87_tan (double a);
double x87_asin (double a);
double x87_acos (double a);
double x87_atan (double a);
double x87_atan2 (double a, double b);
double x87_sqrt (double a);
double x87_pow (double a, double b);
double x87_mod (double a, double b);
double x87_log (double a);
double x87_log10 (double a);
double x87_exp (double a);
double x87_deg (double a);
double x87_rad (double a);
#endif
