#!/usr/bin/env python3
"""Write stand-ins for the Apple C headers host/ includes, so that its C files can be compiled and linked for iPhone
on a computer without Apple's SDK (tools/ios_link.py check). Only what host/ uses is declared, from the documented
interfaces. They are for finding mistakes early: an app is built with Apple's own.

  make_headers.py OUT_DIR
"""
import os, sys

HEADERS = {
'sys/cdefs.h': '',
'sys/types.h': '''#include <stdint.h>
#include <stddef.h>
typedef long ssize_t; typedef long long off_t; typedef int pid_t; typedef unsigned uid_t, gid_t; typedef unsigned short mode_t;
typedef int dev_t; typedef unsigned long long ino_t; typedef long time_t; typedef int suseconds_t; typedef unsigned useconds_t; typedef unsigned long clock_t;
typedef unsigned char u_char; typedef unsigned short u_short; typedef unsigned u_int; typedef unsigned long u_long;''',
'sys/_timespec.h': '#include <sys/types.h>\nstruct timespec { time_t tv_sec; long tv_nsec; };\nstruct timeval { time_t tv_sec; suseconds_t tv_usec; };',
'alloca.h': '#define alloca(n) __builtin_alloca(n)',
'stdlib.h': '''#include <sys/types.h>
#include <alloca.h>
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX 0x7fffffff
void *malloc(size_t), *calloc(size_t, size_t), *realloc(void*, size_t); void free(void*); int posix_memalign(void**, size_t, size_t);
void exit(int) __attribute__((noreturn)); void _Exit(int) __attribute__((noreturn)); void abort(void) __attribute__((noreturn)); int atexit(void (*)(void));
char* getenv(const char*); int setenv(const char*, const char*, int); int unsetenv(const char*);
int atoi(const char*); long atol(const char*); long long atoll(const char*); double atof(const char*); long strtol(const char*, char**, int); unsigned long strtoul(const char*, char**, int);
long long strtoll(const char*, char**, int); unsigned long long strtoull(const char*, char**, int); double strtod(const char*, char**); float strtof(const char*, char**);
void qsort(void*, size_t, size_t, int (*)(const void*, const void*)); void* bsearch(const void*, const void*, size_t, size_t, int (*)(const void*, const void*));
int abs(int); long labs(long); long long llabs(long long); int rand(void); void srand(unsigned); uint32_t arc4random(void); void arc4random_buf(void*, size_t);
char* realpath(const char*, char*); int mkstemp(char*);''',
'string.h': '''#include <sys/types.h>
void *memcpy(void*, const void*, size_t), *memmove(void*, const void*, size_t), *memset(void*, int, size_t), *memchr(const void*, int, size_t), *memmem(const void*, size_t, const void*, size_t); int memcmp(const void*, const void*, size_t);
size_t strlen(const char*), strnlen(const char*, size_t), strcspn(const char*, const char*), strspn(const char*, const char*), strlcpy(char*, const char*, size_t), strlcat(char*, const char*, size_t);
int strcmp(const char*, const char*), strncmp(const char*, const char*, size_t); char *strcpy(char*, const char*), *strncpy(char*, const char*, size_t), *strcat(char*, const char*), *strncat(char*, const char*, size_t);
char *strchr(const char*, int), *strrchr(const char*, int), *strstr(const char*, const char*), *strpbrk(const char*, const char*), *strtok(char*, const char*), *strtok_r(char*, const char*, char**), *strdup(const char*), *strndup(const char*, size_t), *strerror(int);
#include <strings.h>''',
'strings.h': '#include <sys/types.h>\nint strcasecmp(const char*, const char*); int strncasecmp(const char*, const char*, size_t); int ffs(int); void bzero(void*, size_t);',
'stdio.h': '''#include <sys/types.h>
#include <stdarg.h>
typedef struct __sFILE FILE; extern FILE *__stdinp, *__stdoutp, *__stderrp;
#define stdin __stdinp
#define stdout __stdoutp
#define stderr __stderrp
#define EOF (-1)
#define BUFSIZ 1024
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define F_(a, b) __attribute__((format(printf, a, b)))
int printf(const char*, ...) F_(1, 2); int fprintf(FILE*, const char*, ...) F_(2, 3); int sprintf(char*, const char*, ...) F_(2, 3); int snprintf(char*, size_t, const char*, ...) F_(3, 4);
int vprintf(const char*, va_list) F_(1, 0); int vfprintf(FILE*, const char*, va_list) F_(2, 0); int vsprintf(char*, const char*, va_list) F_(2, 0); int vsnprintf(char*, size_t, const char*, va_list) F_(3, 0);
int sscanf(const char*, const char*, ...) __attribute__((format(scanf, 2, 3))); int fscanf(FILE*, const char*, ...) __attribute__((format(scanf, 2, 3)));
FILE *fopen(const char*, const char*), *freopen(const char*, const char*, FILE*), *fdopen(int, const char*); int fclose(FILE*), fflush(FILE*), feof(FILE*), ferror(FILE*), fileno(FILE*), fgetc(FILE*), getc(FILE*), fputc(int, FILE*), putc(int, FILE*), putchar(int), puts(const char*), fputs(const char*, FILE*), ungetc(int, FILE*);
size_t fread(void*, size_t, size_t, FILE*), fwrite(const void*, size_t, size_t, FILE*); char* fgets(char*, int, FILE*); int fseek(FILE*, long, int); long ftell(FILE*); void rewind(FILE*); int fseeko(FILE*, off_t, int); off_t ftello(FILE*);
int setvbuf(FILE*, char*, int, size_t), remove(const char*), rename(const char*, const char*); void clearerr(FILE*), flockfile(FILE*), funlockfile(FILE*), perror(const char*); ssize_t getline(char**, size_t*, FILE*);''',
'math.h': '''#define M_PI 3.14159265358979323846
#define M_PI_2 1.57079632679489661923
#define M_SQRT2 1.41421356237309504880
#define INFINITY __builtin_inff()
#define NAN __builtin_nanf("")
#define HUGE_VAL __builtin_huge_val()
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)
#define M1(n) double n(double); float n##f(float);
#define M2(n) double n(double, double); float n##f(float, float);
M1(sin) M1(cos) M1(tan) M1(asin) M1(acos) M1(atan) M1(sinh) M1(cosh) M1(tanh) M1(exp) M1(exp2) M1(log) M1(log2) M1(log10) M1(sqrt) M1(cbrt) M1(fabs) M1(floor) M1(ceil) M1(round) M1(trunc) M1(rint) M1(nearbyint)
M2(atan2) M2(pow) M2(fmod) M2(hypot) M2(fmin) M2(fmax) M2(copysign) M2(remainder)
long lrint(double), lround(double), lrintf(float), lroundf(float); long long llrint(double), llround(double); double ldexp(double, int), frexp(double, int*), modf(double, double*), fma(double, double, double); float ldexpf(float, int), frexpf(float, int*), modff(float, float*), fmaf(float, float, float);''',
'time.h': '''#include <sys/_timespec.h>
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; long tm_gmtoff; char* tm_zone; };
typedef enum { CLOCK_REALTIME = 0, CLOCK_MONOTONIC = 6, CLOCK_PROCESS_CPUTIME_ID = 12, CLOCK_THREAD_CPUTIME_ID = 16 } clockid_t;
#define CLOCKS_PER_SEC 1000000
time_t time(time_t*), mktime(struct tm*), timegm(struct tm*); double difftime(time_t, time_t); struct tm *localtime(const time_t*), *gmtime(const time_t*), *localtime_r(const time_t*, struct tm*), *gmtime_r(const time_t*, struct tm*); size_t strftime(char*, size_t, const char*, const struct tm*);
int clock_gettime(clockid_t, struct timespec*), nanosleep(const struct timespec*, struct timespec*); clock_t clock(void);''',
'sys/time.h': '#include <sys/_timespec.h>\nint gettimeofday(struct timeval*, void*);',
'unistd.h': '''#include <sys/types.h>
#define R_OK 4
#define W_OK 2
#define F_OK 0
#define _SC_NPROCESSORS_ONLN 58
#define _SC_PAGESIZE 29
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
int access(const char*, int), close(int), unlink(const char*), rmdir(const char*), chdir(const char*), ftruncate(int, off_t), truncate(const char*, off_t), fsync(int), dup(int), dup2(int, int), pipe(int[2]), isatty(int), usleep(useconds_t), gethostname(char*, size_t), pause(void), getpagesize(void); unsigned sleep(unsigned);
ssize_t read(int, void*, size_t), write(int, const void*, size_t), pread(int, void*, size_t, off_t), pwrite(int, const void*, size_t, off_t), readlink(const char*, char*, size_t); off_t lseek(int, off_t, int); pid_t getpid(void); uid_t getuid(void); char* getcwd(char*, size_t); long sysconf(int); void _exit(int) __attribute__((noreturn));''',
'pthread.h': '''#include <sys/_timespec.h>
#include <sched.h>
typedef struct _opaque_pthread_t* pthread_t; typedef unsigned long pthread_key_t;
typedef struct { long sig; char o[56]; } pthread_attr_t, pthread_mutex_t; typedef struct { long sig; char o[40]; } pthread_cond_t; typedef struct { long sig; char o[8]; } pthread_mutexattr_t, pthread_condattr_t, pthread_once_t; typedef struct { long sig; char o[192]; } pthread_rwlock_t;
#define PTHREAD_MUTEX_INITIALIZER {0x32AAABA7, {0}}
#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER {0x32AAABA2, {0}}
#define PTHREAD_COND_INITIALIZER {0x3CB0B1BB, {0}}
#define PTHREAD_ONCE_INIT {0x30B1BCBA, {0}}
#define PTHREAD_MUTEX_RECURSIVE 2
#define PTHREAD_CREATE_DETACHED 2
int pthread_create(pthread_t*, const pthread_attr_t*, void* (*)(void*), void*), pthread_join(pthread_t, void**), pthread_detach(pthread_t), pthread_equal(pthread_t, pthread_t), pthread_kill(pthread_t, int), pthread_once(pthread_once_t*, void (*)(void)), pthread_main_np(void), pthread_setname_np(const char*), pthread_getname_np(pthread_t, char*, size_t); pthread_t pthread_self(void); void pthread_exit(void*) __attribute__((noreturn));
int pthread_attr_init(pthread_attr_t*), pthread_attr_destroy(pthread_attr_t*), pthread_attr_setstack(pthread_attr_t*, void*, size_t), pthread_attr_setstacksize(pthread_attr_t*, size_t), pthread_attr_setdetachstate(pthread_attr_t*, int);
int pthread_mutex_init(pthread_mutex_t*, const pthread_mutexattr_t*), pthread_mutex_destroy(pthread_mutex_t*), pthread_mutex_lock(pthread_mutex_t*), pthread_mutex_trylock(pthread_mutex_t*), pthread_mutex_unlock(pthread_mutex_t*), pthread_mutexattr_init(pthread_mutexattr_t*), pthread_mutexattr_settype(pthread_mutexattr_t*, int), pthread_mutexattr_destroy(pthread_mutexattr_t*);
int pthread_cond_init(pthread_cond_t*, const pthread_condattr_t*), pthread_cond_destroy(pthread_cond_t*), pthread_cond_wait(pthread_cond_t*, pthread_mutex_t*), pthread_cond_timedwait(pthread_cond_t*, pthread_mutex_t*, const struct timespec*), pthread_cond_signal(pthread_cond_t*), pthread_cond_broadcast(pthread_cond_t*);
int pthread_key_create(pthread_key_t*, void (*)(void*)), pthread_setspecific(pthread_key_t, const void*); void* pthread_getspecific(pthread_key_t);''',
'sched.h': 'int sched_yield(void);',
'errno.h': '#define errno (*__error())\nint* __error(void);\n' + ''.join('#define %s %d\n' % e for e in [('EPERM', 1), ('ENOENT', 2), ('EINTR', 4), ('EIO', 5), ('EBADF', 9), ('ENOMEM', 12), ('EACCES', 13), ('EEXIST', 17), ('ENOTDIR', 20), ('EISDIR', 21), ('EINVAL', 22), ('ENOSPC', 28), ('EPIPE', 32), ('ERANGE', 34), ('EAGAIN', 35), ('EWOULDBLOCK', 35), ('EINPROGRESS', 36), ('EADDRINUSE', 48), ('ECONNRESET', 54), ('ETIMEDOUT', 60), ('ECONNREFUSED', 61), ('ENOTEMPTY', 66)]),
'ctype.h': ''.join('int %s(int);\n' % n for n in 'isalnum isalpha isdigit isxdigit isspace isupper islower isprint ispunct iscntrl isgraph tolower toupper'.split()),
'fcntl.h': '#include <sys/types.h>\nint open(const char*, int, ...), fcntl(int, int, ...);\n' + ''.join('#define %s %s\n' % e for e in [('O_RDONLY', 0), ('O_WRONLY', 1), ('O_RDWR', 2), ('O_NONBLOCK', 4), ('O_APPEND', 8), ('O_CREAT', '0x200'), ('O_TRUNC', '0x400'), ('O_EXCL', '0x800'), ('O_CLOEXEC', '0x1000000'), ('F_GETFL', 3), ('F_SETFL', 4), ('F_FULLFSYNC', 51), ('FD_CLOEXEC', 1), ('F_SETFD', 2)]),
'sys/stat.h': '''#include <sys/_timespec.h>
struct stat { dev_t st_dev; mode_t st_mode; unsigned short st_nlink; ino_t st_ino; uid_t st_uid; gid_t st_gid; dev_t st_rdev; struct timespec st_atimespec, st_mtimespec, st_ctimespec, st_birthtimespec; off_t st_size; long long st_blocks; int st_blksize; unsigned st_flags, st_gen; int st_lspare; long long st_qspare[2]; };
#define st_mtime st_mtimespec.tv_sec
#define st_atime st_atimespec.tv_sec
#define st_ctime st_ctimespec.tv_sec
#define S_ISDIR(m) (((m) & 0170000) == 0040000)
#define S_ISREG(m) (((m) & 0170000) == 0100000)
int stat(const char*, struct stat*), fstat(int, struct stat*), lstat(const char*, struct stat*), mkdir(const char*, mode_t), chmod(const char*, mode_t);''',
'sys/mman.h': '''#include <sys/types.h>
#define PROT_NONE 0
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#define MAP_SHARED 1
#define MAP_PRIVATE 2
#define MAP_FIXED 0x10
#define MAP_ANON 0x1000
#define MAP_ANONYMOUS MAP_ANON
#define MAP_FAILED ((void*)-1)
void* mmap(void*, size_t, int, int, int, off_t); int munmap(void*, size_t), mprotect(void*, size_t, int), msync(void*, size_t, int), madvise(void*, size_t, int), shm_open(const char*, int, ...), shm_unlink(const char*);''',
'dirent.h': '''#include <sys/types.h>
#define DT_DIR 4
#define DT_REG 8
struct dirent { unsigned long long d_ino, d_seekoff; unsigned short d_reclen, d_namlen; unsigned char d_type; char d_name[1024]; }; typedef struct _DIR DIR;
DIR* opendir(const char*); struct dirent* readdir(DIR*); int closedir(DIR*); void rewinddir(DIR*);''',
'signal.h': '''#include <sys/types.h>
typedef struct { void* ss_sp; size_t ss_size; int ss_flags; } stack_t; typedef unsigned sigset_t;
typedef struct { int si_signo, si_errno, si_code; pid_t si_pid; uid_t si_uid; int si_status; void* si_addr; void* si_value; long si_band; unsigned long pad[7]; } siginfo_t;
#define _STRUCT_ARM_THREAD_STATE64 struct __darwin_arm_thread_state64
_STRUCT_ARM_THREAD_STATE64 { uint64_t __x[29], __fp, __lr, __sp, __pc; uint32_t __cpsr, __pad; };
#define __darwin_arm_thread_state64_get_fp(s) ((uintptr_t)(s).__fp)
#define __darwin_arm_thread_state64_get_sp(s) ((uintptr_t)(s).__sp)
#define __darwin_arm_thread_state64_get_lr_fptr(s) ((void*)(uintptr_t)(s).__lr)
#define __darwin_arm_thread_state64_get_pc_fptr(s) ((void*)(uintptr_t)(s).__pc)
struct __darwin_mcontext64 { struct { uint64_t far; uint32_t esr, exception; } __es; _STRUCT_ARM_THREAD_STATE64 __ss; };
typedef struct __darwin_ucontext { int uc_onstack; sigset_t uc_sigmask; stack_t uc_stack; struct __darwin_ucontext* uc_link; size_t uc_mcsize; struct __darwin_mcontext64* uc_mcontext; } ucontext_t;
struct sigaction { union { void (*__sa_handler)(int); void (*__sa_sigaction)(int, siginfo_t*, void*); } __sigaction_u; sigset_t sa_mask; int sa_flags; };
#define sa_handler __sigaction_u.__sa_handler
#define sa_sigaction __sigaction_u.__sa_sigaction
#define SA_ONSTACK 1
#define SA_RESTART 2
#define SA_SIGINFO 0x40
#define SIG_DFL ((void (*)(int))0)
#define SIG_IGN ((void (*)(int))1)
#define SIGINT 2
#define SIGILL 4
#define SIGTRAP 5
#define SIGABRT 6
#define SIGFPE 8
#define SIGKILL 9
#define SIGBUS 10
#define SIGSEGV 11
#define SIGPIPE 13
#define SIGTERM 15
#define SEGV_MAPERR 1
#define SEGV_ACCERR 2
#define FPE_INTDIV 7
#define FPE_INTOVF 8
int sigaction(int, const struct sigaction*, struct sigaction*), sigaltstack(const stack_t*, stack_t*), raise(int), kill(pid_t, int); void (*signal(int, void (*)(int)))(int); int sigemptyset(sigset_t*);''',
'setjmp.h': 'typedef int jmp_buf[48];\nint setjmp(jmp_buf) __attribute__((returns_twice)), _setjmp(jmp_buf) __attribute__((returns_twice)); void longjmp(jmp_buf, int) __attribute__((noreturn)), _longjmp(jmp_buf, int) __attribute__((noreturn));',
'dlfcn.h': 'typedef struct { const char* dli_fname; void* dli_fbase; const char* dli_sname; void* dli_saddr; } Dl_info;\nint dladdr(const void*, Dl_info*);\n#define RTLD_NOW 2\n#define RTLD_LOCAL 4\nvoid *dlopen(const char*, int), *dlsym(void*, const char*);',
'execinfo.h': 'int backtrace(void**, int); void backtrace_symbols_fd(void* const*, int, int);',
'sys/ioctl.h': 'int ioctl(int, unsigned long, ...);\n#define FIONBIO 0x8004667eUL\n#define FIONREAD 0x4004667fUL',
'sys/uio.h': '#include <sys/types.h>\nstruct iovec { void* iov_base; size_t iov_len; };',
'sys/select.h': '#include <sys/_timespec.h>\ntypedef struct { int b[32]; } fd_set;\n#define FD_ZERO(s) __builtin_memset((s), 0, sizeof(fd_set))\n#define FD_SET(n, s) ((s)->b[(n) / 32] |= 1 << ((n) % 32))\n#define FD_ISSET(n, s) ((s)->b[(n) / 32] >> ((n) % 32) & 1)\nint select(int, fd_set*, fd_set*, fd_set*, struct timeval*);',
'sys/socket.h': '''#include <sys/types.h>
typedef unsigned socklen_t; typedef unsigned char sa_family_t; struct sockaddr { unsigned char sa_len; sa_family_t sa_family; char sa_data[14]; }; struct sockaddr_storage { unsigned char ss_len; sa_family_t ss_family; char pad[126]; };
#define AF_INET 2
#define AF_INET6 30
#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define SOL_SOCKET 0xffff
#define SO_REUSEADDR 4
#define SO_BROADCAST 0x20
#define SO_ERROR 0x1007
#define SO_NOSIGPIPE 0x1022
#define SO_RCVTIMEO 0x1006
#define SO_SNDTIMEO 0x1005
#define MSG_PEEK 2
#define MSG_DONTWAIT 0x80
#define MSG_NOSIGNAL 0x80000
int socket(int, int, int), bind(int, const struct sockaddr*, socklen_t), listen(int, int), accept(int, struct sockaddr*, socklen_t*), connect(int, const struct sockaddr*, socklen_t), setsockopt(int, int, int, const void*, socklen_t), getsockopt(int, int, int, void*, socklen_t*), getsockname(int, struct sockaddr*, socklen_t*), shutdown(int, int); ssize_t send(int, const void*, size_t, int), recv(int, void*, size_t, int), sendto(int, const void*, size_t, int, const struct sockaddr*, socklen_t), recvfrom(int, void*, size_t, int, struct sockaddr*, socklen_t*);''',
'netinet/in.h': '#include <sys/socket.h>\nstruct in_addr { uint32_t s_addr; }; struct sockaddr_in { unsigned char sin_len; sa_family_t sin_family; uint16_t sin_port; struct in_addr sin_addr; char sin_zero[8]; };\n#define INADDR_ANY 0u\n#define INADDR_LOOPBACK 0x7f000001u\n#define IPPROTO_TCP 6\n#define IPPROTO_UDP 17\n#define htons(x) __builtin_bswap16(x)\n#define ntohs(x) __builtin_bswap16(x)\n#define htonl(x) __builtin_bswap32(x)\n#define ntohl(x) __builtin_bswap32(x)',
'netinet/tcp.h': '#define TCP_NODELAY 1',
'arpa/inet.h': '#include <netinet/in.h>\nint inet_pton(int, const char*, void*); const char* inet_ntop(int, const void*, char*, socklen_t); uint32_t inet_addr(const char*);',
'mach/mach.h': '''#include <sys/types.h>
typedef int kern_return_t; typedef unsigned mach_port_t, vm_map_t, natural_t, mach_msg_type_number_t; typedef uintptr_t vm_address_t, vm_size_t, vm_offset_t; typedef int vm_prot_t, boolean_t; typedef unsigned vm_inherit_t; typedef int* vm_region_recurse_info_t;
#define KERN_SUCCESS 0
#define VM_FLAGS_FIXED 0
#define VM_FLAGS_ANYWHERE 1
#define VM_INHERIT_NONE 2u
extern mach_port_t mach_task_self_;
#define mach_task_self() mach_task_self_
typedef struct { vm_prot_t protection, max_protection; vm_inherit_t inheritance; unsigned long long offset; unsigned user_tag, pages_resident, rest[10]; } vm_region_submap_info_data_64_t;
#define VM_REGION_SUBMAP_INFO_COUNT_64 19
kern_return_t vm_allocate(vm_map_t, vm_address_t*, vm_size_t, int), vm_deallocate(vm_map_t, vm_address_t, vm_size_t), vm_remap(vm_map_t, vm_address_t*, vm_size_t, vm_address_t, int, vm_map_t, vm_address_t, boolean_t, vm_prot_t*, vm_prot_t*, vm_inherit_t), vm_read_overwrite(vm_map_t, vm_address_t, vm_size_t, vm_address_t, vm_size_t*), vm_region_recurse_64(vm_map_t, vm_address_t*, vm_size_t*, natural_t*, vm_region_recurse_info_t, mach_msg_type_number_t*);
char* mach_error_string(kern_return_t);
typedef natural_t* task_info_t; typedef struct { uint64_t virtual_size, rest[16], phys_footprint, more[20]; } task_vm_info_data_t; kern_return_t task_info(mach_port_t, natural_t, task_info_t, mach_msg_type_number_t*);
#define TASK_VM_INFO 22
#define TASK_VM_INFO_COUNT ((mach_msg_type_number_t)(sizeof(task_vm_info_data_t) / sizeof(natural_t)))
#ifndef FALSE
#define FALSE 0
#define TRUE 1
#endif
''' + ''.join('#define VM_MEMORY_%s %d\n' % e for e in [('MALLOC', 1), ('MALLOC_SMALL', 2), ('MALLOC_LARGE', 3), ('MALLOC_HUGE', 4), ('MALLOC_TINY', 7), ('MALLOC_NANO', 11), ('IOKIT', 21), ('STACK', 30), ('LAYERKIT', 51), ('COREGRAPHICS', 42), ('IOACCELERATOR', 100), ('IOSURFACE', 91), ('ROSETTA', 230)]),
'sys/resource.h': '#include <sys/types.h>\n#include <sys/time.h>\nstruct rusage { struct timeval ru_utime, ru_stime; long ru_rest[14]; }; enum { RUSAGE_SELF = 0 }; int getrusage(int, struct rusage*);',
'mach/mach_vm.h': '#error mach_vm.h unsupported.',   # as in the iPhone SDK
'mach/mach_time.h': '#include <sys/types.h>\ntypedef struct { uint32_t numer, denom; } mach_timebase_info_data_t; uint64_t mach_absolute_time(void); int mach_timebase_info(mach_timebase_info_data_t*);',
'mach-o/dyld.h': '#include <sys/types.h>\nint _NSGetExecutablePath(char*, uint32_t*);',
'mach-o/loader.h': '#include <sys/types.h>\nstruct mach_header_64 { uint32_t magic; int cputype, cpusubtype; uint32_t filetype, ncmds, sizeofcmds, flags, reserved; };',
'mach-o/ldsyms.h': '#include <mach-o/loader.h>\nextern const struct mach_header_64 _mh_execute_header, _mh_dylib_header;',
'mach-o/getsect.h': '#include <mach-o/loader.h>\nuint8_t* getsectiondata(const struct mach_header_64*, const char*, const char*, unsigned long*);',
'libkern/OSCacheControl.h': '#include <sys/types.h>\nvoid sys_icache_invalidate(void*, size_t);',
'AvailabilityMacros.h': '',
'Availability.h': '',
'TargetConditionals.h': '#undef TARGET_OS_IPHONE\n#undef TARGET_OS_MAC\n#undef TARGET_OS_TV\n#undef TARGET_OS_SIMULATOR\n#undef TARGET_IPHONE_SIMULATOR\n#undef TARGET_OS_VISION\n#define TARGET_OS_MAC 1\n#define TARGET_OS_IPHONE 1\n#define TARGET_OS_TV 0\n#define TARGET_OS_SIMULATOR 0\n#define TARGET_IPHONE_SIMULATOR 0\n#define TARGET_OS_VISION 0',
'wchar.h': '#include <stddef.h>\n#include <stdio.h>\nsize_t wcslen(const wchar_t*); wchar_t *wcscpy(wchar_t*, const wchar_t*), *wcsncpy(wchar_t*, const wchar_t*, size_t), *wcscat(wchar_t*, const wchar_t*); int wcscmp(const wchar_t*, const wchar_t*);\ntypedef union { char b[128]; long long a; } mbstate_t; size_t wcsrtombs(char*, const wchar_t**, size_t, mbstate_t*), mbsrtowcs(wchar_t*, const char**, size_t, mbstate_t*);',
'assert.h': 'void __assert_rtn(const char*, const char*, int, const char*) __attribute__((noreturn));\n#undef assert\n#define assert(e) ((e) ? (void)0 : __assert_rtn(__func__, __FILE__, __LINE__, #e))',
'inttypes.h': '#include <stdint.h>\n#define PRIu64 "llu"\n#define PRId64 "lld"\n#define PRIx64 "llx"\n#define PRIX64 "llX"\n#define PRIu32 "u"\n#define PRId32 "d"\n#define PRIx32 "x"\n#define PRIX32 "X"',
'locale.h': '#define LC_ALL 0\n#define LC_NUMERIC 4\nchar* setlocale(int, const char*);',
}

out = sys.argv[1]
for name, text in HEADERS.items():
    path = os.path.join(out, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    guard = '' if name in ('assert.h',) else '#pragma once\n'
    open(path, 'w', newline='\n').write(guard + text + '\n')
print(len(HEADERS), 'headers in', out)
