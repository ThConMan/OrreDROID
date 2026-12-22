#ifndef ORRE_ANDROID_LOG_H
#define ORRE_ANDROID_LOG_H
/* stderr (and stdout) into a file, in the launcher's process and the games'. Not freopen: that closes the number first, and
 * a thread of the system's that opens something just then gets it, and has it taken away again. The launcher crashed as it
 * opened that way: its log had the number of the drawing thread's binder ("gralloc-mapper is missing"). dup2 swaps the two
 * with nothing in between. */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* is the number free, or what the system starts every app with (or a log of ours)? */
static inline int orre_log_number(int number)
{
    char link[32], at[512];
    snprintf(link, sizeof link, "/proc/self/fd/%d", number);
    const ssize_t n = readlink(link, at, sizeof at - 1);
    if (n <= 0) return 1;
    at[n] = 0;
    const size_t end = (size_t)n > 4 ? (size_t)n - 4 : 0;
    return !strcmp(at, "/dev/null") || !strncmp(at, "pipe:", 5) || !strcmp(at + end, ".log");
}

static inline int orre_log_to(const char* path, int out_too)
{
    const int file = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0600);
    if (file < 0) return 0;
    const int err = file == STDERR_FILENO || (orre_log_number(STDERR_FILENO) && dup2(file, STDERR_FILENO) >= 0);
    if (err) setvbuf(stderr, NULL, _IONBF, 0);
    if (out_too && (file == STDOUT_FILENO || (orre_log_number(STDOUT_FILENO) && dup2(file, STDOUT_FILENO) >= 0)))
        setvbuf(stdout, NULL, _IONBF, 0);
    if (file > STDERR_FILENO) close(file);
    return err;
}
#endif
