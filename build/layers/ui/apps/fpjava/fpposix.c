/* FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
 * fpposix.c -- the POSIX half of FP_Symbian's small POSIX layer for the Java runtime (fpsymb.cpp does the work).
 *
 * The calls the Java runtime makes (phoneME with Phorepoc's javacall port, recipes in docs/j2me.md), compiled
 * against Symbian's Open C headers (epoc32/include/stdapis), the structures its callers see: pthread mutexes,
 * condition variables and threads, files and directories, clock_gettime/nanosleep, getenv, the errno, and the
 * stdio calls that only print (to the debug port). No Open C library underneath: the work is fpsymb.cpp's, on the
 * native API. A static part of the runtime's EXE (2026-11-30).
 */
#include <pthread.h>
#include <errno.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>

/* fpsymb.cpp */
void fpb_debug(const char* aText, int aLength);
void* fpb_mutex_create(void);
void fpb_mutex_lock(void* aM);
void fpb_mutex_unlock(void* aM);
void fpb_mutex_destroy(void* aM);
void* fpb_cond_create(void);
int fpb_cond_wait(void* aC, void* aM, long long aTimeoutUs);
void fpb_cond_signal(void* aC);
void fpb_cond_broadcast(void* aC);
void fpb_cond_destroy(void* aC);
unsigned int fpb_thread_create(void* (*aFn)(void*), void* aArg, int aStack);
int fpb_thread_join(unsigned int aT, void** aResult);
int fpb_thread_detach(unsigned int aT);
unsigned int fpb_thread_self(void);
long long fpb_time_us(void);
long long fpb_monotonic_us(void);
void fpb_sleep_us(long long aUs);
void* fpb_file_open(const char* aPath, int aMode, int aCreate, int aTruncate, int* aError);
int fpb_file_read(void* aF, void* aBuf, int aLength, long long* aPos);
int fpb_file_write(void* aF, const void* aBuf, int aLength, long long* aPos);
long long fpb_file_size(void* aF);
int fpb_file_truncate(void* aF, long long aSize);
int fpb_file_flush(void* aF);
void fpb_file_close(void* aF);
int fpb_stat(const char* aPath, int* aDir, long long* aSize, long long* aMtime);
int fpb_unlink(const char* aPath);
int fpb_rename(const char* aOld, const char* aNew);
int fpb_mkdir(const char* aPath);
void* fpb_dir_open(const char* aPath);
int fpb_dir_next(void* aD, char* aName, int aMax, int* aDir);
void fpb_dir_close(void* aD);
void* fpb_alloc(unsigned int aSize);
void* fpb_realloc(void* aP, unsigned int aSize);
void fpb_free_mem(void* aP);
void fpb_abort(void);

/* ---- errno: one for the process (the runtime's VM runs in one thread) ---- */
static int TheErrno;
int* __errno(void) { return &TheErrno; }

/* a Symbian error -> errno */
static int Err(int aSymbian)
{
    switch (aSymbian) {
    case -1: case -12: return ENOENT;      /* KErrNotFound, KErrPathNotFound */
    case -4: return ENOMEM;                /* KErrNoMemory */
    case -11: return EEXIST;               /* KErrAlreadyExists */
    case -14: return EBUSY;                /* KErrInUse */
    case -21: case -46: return EACCES;     /* KErrAccessDenied, KErrPermissionDenied */
    case -26: return ENOSPC;               /* KErrDiskFull */
    default: return EIO;
    }
}

/* ---- memory ---- */
void* malloc(size_t n) { return fpb_alloc(n); }
void free(void* p) { if (p) fpb_free_mem(p); }
void* realloc(void* p, size_t n) { return p ? fpb_realloc(p, n) : fpb_alloc(n); }
void* calloc(size_t a, size_t b)
{
    size_t n = a * b;
    void* p = fpb_alloc(n);
    if (p) memset(p, 0, n);
    return p;
}
void abort(void) { fpb_abort(); for (;;) {} }

/* ---- pthread mutexes: the native mutex behind iPtr, made at the first use (static initialisers) ---- */
static int MutexReady(pthread_mutex_t* m)
{
    if (!m->iPtr) {
        m->iPtr = (struct _pthread_mutex_t*)fpb_mutex_create();
        if (!m->iPtr) return ENOMEM;
    }
    return 0;
}

int pthread_mutexattr_init(pthread_mutexattr_t* a) { memset(a, 0, sizeof(*a)); return 0; }
int pthread_mutexattr_destroy(pthread_mutexattr_t* a) { (void)a; return 0; }
int pthread_mutexattr_settype(pthread_mutexattr_t* a, int t) { a->iMutexType = t; return 0; }

int pthread_mutex_init(pthread_mutex_t* m, const pthread_mutexattr_t* a)
{
    (void)a;
    memset(m, 0, sizeof(*m));
    return MutexReady(m);
}

int pthread_mutex_destroy(pthread_mutex_t* m)
{
    if (m->iPtr) fpb_mutex_destroy(m->iPtr);
    m->iPtr = 0;
    return 0;
}

/* RMutex counts re-entries itself: recursive and normal mutexes alike */
int pthread_mutex_lock(pthread_mutex_t* m)
{
    int r = MutexReady(m);
    if (r) return r;
    fpb_mutex_lock(m->iPtr);
    return 0;
}

int pthread_mutex_trylock(pthread_mutex_t* m) { return pthread_mutex_lock(m); }

int pthread_mutex_unlock(pthread_mutex_t* m)
{
    if (!m->iPtr) return EINVAL;
    fpb_mutex_unlock(m->iPtr);
    return 0;
}

/* ---- condition variables: the native one behind iQueue.iHead ---- */
static int CondReady(pthread_cond_t* c)
{
    if (!c->iQueue.iHead) {
        c->iQueue.iHead = (struct _CondNode*)fpb_cond_create();
        if (!c->iQueue.iHead) return ENOMEM;
    }
    return 0;
}

int pthread_cond_init(pthread_cond_t* c, const pthread_condattr_t* a)
{
    (void)a;
    memset(c, 0, sizeof(*c));
    return CondReady(c);
}

int pthread_cond_destroy(pthread_cond_t* c)
{
    if (c->iQueue.iHead) fpb_cond_destroy(c->iQueue.iHead);
    c->iQueue.iHead = 0;
    return 0;
}

int pthread_cond_wait(pthread_cond_t* c, pthread_mutex_t* m)
{
    int r = CondReady(c);
    if (!r) r = MutexReady(m);
    if (r) return r;
    fpb_cond_wait(c->iQueue.iHead, m->iPtr, -1);
    return 0;
}

int pthread_cond_timedwait(pthread_cond_t* c, pthread_mutex_t* m, const struct timespec* t)
{
    long long now, until, wait;
    int r = CondReady(c);
    if (!r) r = MutexReady(m);
    if (r) return r;
    now = fpb_time_us();
    until = (long long)t->tv_sec * 1000000 + t->tv_nsec / 1000;
    wait = until - now;
    if (wait <= 0) return ETIMEDOUT;
    return fpb_cond_wait(c->iQueue.iHead, m->iPtr, wait) == 0 ? 0 : ETIMEDOUT;
}

int pthread_cond_signal(pthread_cond_t* c) { if (!CondReady(c)) fpb_cond_signal(c->iQueue.iHead); return 0; }
int pthread_cond_broadcast(pthread_cond_t* c) { if (!CondReady(c)) fpb_cond_broadcast(c->iQueue.iHead); return 0; }

/* ---- threads; the attribute keeps only the stack size (its first word) ---- */
int pthread_attr_init(pthread_attr_t* a) { memset(a, 0, sizeof(*a)); return 0; }
int pthread_attr_destroy(pthread_attr_t* a) { (void)a; return 0; }
int pthread_attr_setstacksize(pthread_attr_t* a, size_t s) { *(int*)a->totalSize = (int)s; return 0; }

int pthread_create(pthread_t* h, pthread_attr_t* a, thread_begin_routine f, void* arg)
{
    unsigned int t = fpb_thread_create(f, arg, a ? *(int*)a->totalSize : 0);
    if (!t) return EAGAIN;
    *h = t;
    return 0;
}

int pthread_join(pthread_t h, void** result) { return fpb_thread_join(h, result); }
int pthread_detach(pthread_t h) { return fpb_thread_detach(h); }
pthread_t pthread_self(void) { return fpb_thread_self(); }
int pthread_equal(pthread_t a, pthread_t b) { return a == b; }

/* ---- time ---- */
int clock_gettime(clockid_t id, struct timespec* t)
{
    long long us = id == CLOCK_REALTIME ? fpb_time_us() : fpb_monotonic_us();
    t->tv_sec = (time_t)(us / 1000000);
    t->tv_nsec = (long)(us % 1000000) * 1000;
    return 0;
}

time_t time(time_t* t)
{
    time_t s = (time_t)(fpb_time_us() / 1000000);
    if (t) *t = s;
    return s;
}

int nanosleep(const struct timespec* t, struct timespec* rest)
{
    if (rest) { rest->tv_sec = 0; rest->tv_nsec = 0; }
    fpb_sleep_us((long long)t->tv_sec * 1000000 + t->tv_nsec / 1000);
    return 0;
}

/* ---- the environment: none (phehost's defaults: home c:/phejava, configuration z:/phejava/cfg) ---- */
/* the environment: PHE_JAVA_HOME only, from fpjava's "-home <dir>" (fpmain.cpp): phehost's dir.c takes the Java home,
   where a MIDlet suite's record stores are, from it. fphome gives each installed suite its own (fpjinstall.cpp) */
static char TheJavaHome[256];

void fpj_set_java_home(const char* dir)
{
    size_t n = strlen(dir);
    if (n >= sizeof(TheJavaHome)) n = sizeof(TheJavaHome) - 1;
    memcpy(TheJavaHome, dir, n);
    TheJavaHome[n] = 0;
}

char* getenv(const char* name)
{
    if (TheJavaHome[0] && strcmp(name, "PHE_JAVA_HOME") == 0) return TheJavaHome;
    return 0;
}

/* ---- files: a small table of native files ---- */
#define FP_FILES 32
static struct { void* f; long long pos; } TheFiles[FP_FILES];

int open(const char* path, int flags, ...)
{
    int i, e = 0, mode = (flags & O_ACCMODE) == O_RDONLY ? 0 : (flags & O_ACCMODE) == O_WRONLY ? 1 : 2;
    void* f;
    for (i = 3; i < FP_FILES && TheFiles[i].f; ++i) {}
    if (i == FP_FILES) { errno = EMFILE; return -1; }
    f = fpb_file_open(path, mode, (flags & O_CREAT) != 0, (flags & O_TRUNC) != 0, &e);
    if (!f) { errno = Err(e); return -1; }
    TheFiles[i].f = f;
    TheFiles[i].pos = (flags & O_APPEND) ? fpb_file_size(f) : 0;
    return i;
}

static int Bad(int fd) { return fd < 3 || fd >= FP_FILES || !TheFiles[fd].f; }

int close(int fd)
{
    if (Bad(fd)) { errno = EBADF; return -1; }
    fpb_file_close(TheFiles[fd].f);
    TheFiles[fd].f = 0;
    return 0;
}

ssize_t read(int fd, void* buf, size_t n)
{
    int r;
    if (Bad(fd)) { errno = EBADF; return -1; }
    r = fpb_file_read(TheFiles[fd].f, buf, (int)n, &TheFiles[fd].pos);
    if (r < 0) { errno = Err(r); return -1; }
    return r;
}

ssize_t write(int fd, const void* buf, size_t n)
{
    int r;
    if (fd == 1 || fd == 2) { fpb_debug((const char*)buf, (int)n); return (ssize_t)n; }
    if (Bad(fd)) { errno = EBADF; return -1; }
    r = fpb_file_write(TheFiles[fd].f, buf, (int)n, &TheFiles[fd].pos);
    if (r < 0) { errno = Err(r); return -1; }
    return r;
}

off_t lseek(int fd, off_t off, int whence)
{
    long long base;
    if (Bad(fd)) { errno = EBADF; return -1; }
    base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? TheFiles[fd].pos : fpb_file_size(TheFiles[fd].f);
    TheFiles[fd].pos = base + off;
    return (off_t)TheFiles[fd].pos;
}

int ftruncate(int fd, off_t size)
{
    int r;
    if (Bad(fd)) { errno = EBADF; return -1; }
    r = fpb_file_truncate(TheFiles[fd].f, size);
    if (r) { errno = Err(r); return -1; }
    return 0;
}

int fsync(int fd)
{
    if (Bad(fd)) { errno = EBADF; return -1; }
    fpb_file_flush(TheFiles[fd].f);
    return 0;
}

static void FillStat(struct stat* st, int dir, long long size, long long mtime)
{
    memset(st, 0, sizeof(*st));
    st->st_mode = dir ? (S_IFDIR | 0777) : (S_IFREG | 0666);
    st->st_size = size;
    st->st_mtime = (time_t)mtime;
    st->st_atime = (time_t)mtime;
    st->st_ctime = (time_t)mtime;
    st->st_nlink = 1;
}

int stat(const char* path, struct stat* st)
{
    int dir = 0, r;
    long long size = 0, mtime = 0;
    r = fpb_stat(path, &dir, &size, &mtime);
    if (r) { errno = Err(r); return -1; }
    FillStat(st, dir, size, mtime);
    return 0;
}

int fstat(int fd, struct stat* st)
{
    if (Bad(fd)) { errno = EBADF; return -1; }
    FillStat(st, 0, fpb_file_size(TheFiles[fd].f), 0);
    return 0;
}

int unlink(const char* path) { int r = fpb_unlink(path); if (r) { errno = Err(r); return -1; } return 0; }
int rename(const char* a, const char* b) { int r = fpb_rename(a, b); if (r) { errno = Err(r); return -1; } return 0; }
int mkdir(const char* path, mode_t m)
{
    int r = fpb_mkdir(path);
    (void)m;
    if (r) { errno = Err(r); return -1; }
    return 0;
}

/* ---- directories ---- */
struct _fp_dir { void* d; struct dirent e; };

DIR* opendir(const char* path)
{
    struct _fp_dir* d;
    void* n = fpb_dir_open(path);
    if (!n) { errno = ENOENT; return 0; }
    d = (struct _fp_dir*)calloc(1, sizeof(*d));
    if (!d) { fpb_dir_close(n); errno = ENOMEM; return 0; }
    d->d = n;
    return (DIR*)d;
}

struct dirent* readdir(DIR* dir)
{
    struct _fp_dir* d = (struct _fp_dir*)dir;
    int isdir = 0;
    if (!fpb_dir_next(d->d, d->e.d_name, sizeof(d->e.d_name), &isdir)) return 0;
    d->e.d_namlen = (unsigned char)strlen(d->e.d_name);
    d->e.d_type = isdir ? DT_DIR : DT_REG;
    d->e.d_reclen = sizeof(d->e);
    return &d->e;
}

int closedir(DIR* dir)
{
    struct _fp_dir* d = (struct _fp_dir*)dir;
    fpb_dir_close(d->d);
    free(d);
    return 0;
}

/* ---- stdio: newlib's own (libc.a): stdin, stdout and stderr are its FILEs (struct _reent: _errno, then _stdin,
 * _stdout, _stderr), and its system calls below go to this file's descriptors; 1 and 2 to the debug port ---- */
extern void* _impure_ptr;
FILE* __stdin(void) { return ((FILE**)_impure_ptr)[1]; }
FILE* __stdout(void) { return ((FILE**)_impure_ptr)[2]; }
FILE* __stderr(void) { return ((FILE**)_impure_ptr)[3]; }

int _open(const char* path, int flags, int mode) { return open(path, flags, mode); }
int _close(int fd) { return close(fd); }
int _read(int fd, void* buf, size_t n) { return (int)read(fd, buf, n); }
int _write(int fd, const void* buf, size_t n) { return (int)write(fd, buf, n); }
int _lseek(int fd, int off, int whence) { return (int)lseek(fd, off, whence); }
/* newlib's struct stat is not Open C's: nothing is written into it; a failure makes newlib buffer the file in the
 * ordinary way (__swhatbuf_r) */
int _fstat(int fd, void* st) { (void)fd; (void)st; errno = ENOSYS; return -1; }
int _isatty(int fd) { return fd >= 0 && fd < 3; }
int _getpid(void) { return 1; }
int _kill(int pid, int sig) { (void)pid; (void)sig; errno = EINVAL; return -1; }
void _exit(int code) { (void)code; fpb_abort(); for (;;) {} }

/* ---- newlib (libc.a, linked statically for the string, formatting and maths functions): its allocator calls
 * go to the same heap, and it has no sbrk ---- */
struct _reent;
void* _malloc_r(struct _reent* r, size_t n) { (void)r; return malloc(n); }
void _free_r(struct _reent* r, void* p) { (void)r; free(p); }
void* _calloc_r(struct _reent* r, size_t a, size_t b) { (void)r; return calloc(a, b); }
void* _realloc_r(struct _reent* r, void* p, size_t n) { (void)r; return realloc(p, n); }
void* _sbrk(int n) { (void)n; return (void*)-1; }

/* newlib's exit runs the .fini_array through these; the EXE has none (the process ends through Symbian) */
void _fini(void) {}
void __libc_fini(void* p) { (void)p; }
void (*__fini_array_start[1])(void) = { 0 };
void (*__fini_array_end[1])(void) = { 0 };
