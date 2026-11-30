// Minimal POSIX shims so BlockArray/History (scrollback) build on Windows (MSVC).
#pragma once
#ifdef _WIN32
#ifndef _CRT_NONSTDC_NO_DEPRECATE
#define _CRT_NONSTDC_NO_DEPRECATE
#endif
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>

#define PROT_READ  1
#define PROT_WRITE 2
#define MAP_PRIVATE 2
#define MAP_ANON   0x20
#define MAP_FAILED ((void *)-1)

static inline int getpagesize() { return 4096; }

static inline int ftruncate(int fd, long long len) { return _chsize_s(fd, len) == 0 ? 0 : -1; }

// mmap emulation: allocates a buffer; for file maps copies the requested bytes (read-only use).
static inline void *mmap(void *, size_t len, int, int flags, int fd, long long off)
{
    char *p = (char *)malloc(len);
    if (!p) return MAP_FAILED;
    if (flags & MAP_ANON) { memset(p, 0, len); return p; }
    long long cur = _telli64(fd);
    _lseeki64(fd, off, SEEK_SET);
    size_t got = 0;
    while (got < len) {
        size_t want = len - got;
        if (want > (1u << 20)) want = (1u << 20);
        int n = _read(fd, p + got, (unsigned)want);
        if (n <= 0) break;
        got += (size_t)n;
    }
    _lseeki64(fd, cur, SEEK_SET);
    if (got < len) memset(p + got, 0, len - got);
    return p;
}
static inline int munmap(void *p, size_t) { free(p); return 0; }

// MSVC tmpfile() writes to the drive root (needs admin): use the temp dir, auto-deleted on close.
static inline FILE *win_tmpfile()
{
    char *name = _tempnam(nullptr, "crt");
    if (!name) return nullptr;
    FILE *f = fopen(name, "w+bD");
    free(name);
    return f;
}
#define tmpfile win_tmpfile
#endif
