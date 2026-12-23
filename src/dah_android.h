/* What Android needs that other hosts do not (src/dah_android.c). */
#ifndef DAH_ANDROID_H
#define DAH_ANDROID_H

/* Moves to HOME, the app's own folder (GameActivity sets it), and sends stdout
 * and stderr to the system log, tag "dah" (adb logcat -s dah). */
void dah_android_start(void);
/* Waits, at most half a second, until everything printed has reached it. */
void dah_android_log_flush(void);

/* <execinfo.h>'s two calls: bionic has them only from API 33. */
int  dah_android_backtrace(void **frames, int max);
void dah_android_backtrace_print(void *const *frames, int n, int fd);
#define backtrace dah_android_backtrace
#define backtrace_symbols_fd dah_android_backtrace_print

#endif
