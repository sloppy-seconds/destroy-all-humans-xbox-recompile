/*
 * Android host support: the log, and a host stack walk for the fault report.
 *
 * An app's stdout and stderr lead to /dev/null. Everything this project says
 * (and the frame timings a first run is for) goes there, so both are pointed at
 * a pipe that a thread copies, line by line, to the system log.
 */
#include "dah_android.h"

#include <android/log.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <unwind.h>

static int s_pipe_rd = -1;
static volatile int s_busy;

static void *log_thread(void *arg)
{
    char in[4096], line[1024];      /* logd cuts entries near 4 KB */
    size_t n = 0;
    ssize_t r, i;
    (void)arg;
    for (;;) {
        s_busy = 0;
        r = read(s_pipe_rd, in, sizeof in);
        s_busy = 1;
        if (r == 0 || (r < 0 && errno != EINTR))
            return NULL;
        for (i = 0; i < r; i++) {
            if (in[i] != '\n')
                line[n++] = in[i];
            if (in[i] == '\n' || n == sizeof line - 1) {
                line[n] = '\0';
                __android_log_write(ANDROID_LOG_INFO, "dah", line);
                n = 0;
            }
        }
    }
}

void dah_android_start(void)
{
    pthread_t th;
    int p[2];

    /* A process starts in "/", where nothing can be written. */
    if (getenv("HOME") && chdir(getenv("HOME")) != 0)
        __android_log_write(ANDROID_LOG_WARN, "dah", "no working directory");
    if (s_pipe_rd >= 0 || pipe(p) != 0)
        return;
    s_pipe_rd = p[0];
    if (pthread_create(&th, NULL, log_thread, NULL) != 0) {
        close(p[0]);
        close(p[1]);
        s_pipe_rd = -1;
        return;
    }
    pthread_detach(th);
    dup2(p[1], STDOUT_FILENO);
    dup2(p[1], STDERR_FILENO);
    close(p[1]);
    setvbuf(stdout, NULL, _IOLBF, 0);
}

void dah_android_log_flush(void)
{
    int i, left = 0;
    struct timespec ms5 = { 0, 5000000 };
    if (s_pipe_rd < 0)
        return;
    for (i = 0; i < 100; i++) {
        if (ioctl(s_pipe_rd, FIONREAD, &left) == 0 && left == 0 && !s_busy)
            return;
        nanosleep(&ms5, NULL);
    }
}

struct walk { void **out; int n, max; };

static _Unwind_Reason_Code walk_one(struct _Unwind_Context *c, void *arg)
{
    struct walk *w = arg;
    uintptr_t pc = _Unwind_GetIP(c);
    if (!pc || w->n == w->max)
        return _URC_END_OF_STACK;
    w->out[w->n++] = (void *)pc;
    return _URC_NO_REASON;
}

int dah_android_backtrace(void **frames, int max)
{
    struct walk w = { frames, 0, max };
    _Unwind_Backtrace(walk_one, &w);
    return w.n;
}

/* "library+offset": what llvm-addr2line and ndk-stack take against the
 * unstripped libmain.so in build-android/. */
void dah_android_backtrace_print(void *const *frames, int n, int fd)
{
    int i;
    for (i = 0; i < n; i++) {
        Dl_info d;
        if (dladdr(frames[i], &d) && d.dli_fbase)
            dprintf(fd, "    #%02d %s+0x%zx %s\n", i, d.dli_fname ? d.dli_fname : "?",
                    (size_t)((char *)frames[i] - (char *)d.dli_fbase),
                    d.dli_sname ? d.dli_sname : "");
        else
            dprintf(fd, "    #%02d %p\n", i, frames[i]);
    }
}
