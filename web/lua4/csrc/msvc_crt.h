/* msvc_crt.h -- the game's C runtime behaviours that Lua 4.0 shows (msvc_crt.c) */
#ifndef msvc_crt_h
#define msvc_crt_h
int msvc_sprintf (char *buf, const char *fmt, ...);
double msvc_strtod (const char *s, char **endptr);
int msvc_ftol (double x);
int msvc_cvttss2si (double x);
#endif
