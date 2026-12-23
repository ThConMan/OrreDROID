/* Linux: cc -O2 -ffunction-sections -Wl,--gc-sections tools/test_disc_read.c -pthread -o /tmp/test_disc_read && /tmp/test_disc_read */
#include "../host/dvd.c"
#include <assert.h>
#include <setjmp.h>

static jmp_buf fatal;
static int seeks, reads, seek_error, timeouts;
static size_t pos;
static u8 data[2 * 1024 * 1024 + 128], result[sizeof data];

int colo_bundle_pread(void* dst, u64 off, u64 len) { abort(); }
void colo_fatal(const char* fmt, ...) { longjmp(fatal, 1); }

static int seek_disc(void* cookie, off64_t* off, int whence)
{
    assert(whence == SEEK_SET && *off == 0);
    seeks++;
    if (seek_error) { errno = seek_error; return -1; }
    pos = 0;
    return 0;
}

static ssize_t read_disc(void* cookie, char* dst, size_t size)
{
    reads++;
    /* Time out partway through a transfer. The retry must seek back and
     * overwrite even the bytes that seemed to succeed. */
    if (timeouts) {
        if (!pos) { memset(dst, 0, 64); pos = 64; return 64; }
        timeouts--;
        errno = ETIMEDOUT;
        return -1;
    }
    if (seeks > 1) assert(size <= 1024 * 1024);
    if (size > sizeof data - pos) size = sizeof data - pos;
    memcpy(dst, data + pos, size);
    pos += size;
    return size;
}

static void start(int failures, int error)
{
    seeks = reads = 0;
    timeouts = failures;
    seek_error = error;
    disc = fopencookie(NULL, "r", (cookie_io_functions_t){ .seek = seek_disc, .read = read_disc });
    assert(disc);
}

int main(void)
{
    memset(data, 0x73, sizeof data);
    start(1, 0);
    assert(colo_disc_read(result, 0, sizeof result) == sizeof result);
    assert(seeks == 2 && !memcmp(data, result, sizeof data));
    fclose(disc);

    start(2, 0);
    if (!setjmp(fatal)) { colo_disc_read(result, 0, sizeof result); abort(); }
    assert(seeks == 2);
    fclose(disc);

    start(0, EIO);
    if (!setjmp(fatal)) { colo_disc_read(result, 0, 64); abort(); }
    assert(seeks == 1 && reads == 0);
    fclose(disc);

    start(0, 0);
    /* A trimmed image returns a short count, without another attempt. */
    assert(colo_disc_read(result, 32, sizeof result) == sizeof result - 32);
    assert(seeks == 1);
    fclose(disc);
    return 0;
}
