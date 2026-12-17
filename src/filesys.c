/* High-level PC-FX BIOS filesystem API.  See include/pcfx/filesys.h. */
#include <pcfx/filesys.h>

/* Public dispatcher indices supplied by both retail PC-FX and PC-FXGA BIOSes. */
#define FSYS_INIT   0
#define FSYS_FORMAT 4
#define FSYS_DISKFREE 5
#define FSYS_GETBLOCKS 6
#define FSYS_OPEN   7
#define FSYS_READ   8
#define FSYS_WRITE  9
#define FSYS_SEEK   10
#define FSYS_CLOSE  12
#define FSYS_REMOVE 13
#define FSYS_MKDIR  15

extern int filesys_bios_call0(int index);
extern int filesys_bios_call1(int index, u32 a0);
extern int filesys_bios_call2(int index, u32 a0, u32 a1);
extern int filesys_bios_call3(int index, u32 a0, u32 a1, u32 a2);

int filesys_init(void *heap, u32 heap_size)
{
    u32 start = (u32)heap;
    if (!heap || heap_size < 1024U) return -1;
    return filesys_bios_call3(FSYS_INIT, start, start + heap_size, 0);
}

int filesys_format(const char *path)
{
    static const char ok[] = "FILESYS_FORMAT_OK";
    if (!path) return -1;
    return filesys_bios_call2(FSYS_FORMAT, (u32)path, (u32)ok);
}

int filesys_diskfree(const char *path)
{
    if (!path) return -1;
    return filesys_bios_call1(FSYS_DISKFREE, (u32)path);
}

int filesys_getblocks(const char *path)
{
    if (!path) return -1;
    return filesys_bios_call1(FSYS_GETBLOCKS, (u32)path);
}

int filesys_mkdir(const char *path)
{
    if (!path) return -1;
    return filesys_bios_call1(FSYS_MKDIR, (u32)path);
}

int filesys_remove(const char *path)
{
    if (!path) return -1;
    return filesys_bios_call1(FSYS_REMOVE, (u32)path);
}

int filesys_open(const char *path, u32 flags)
{
    if (!path) return -1;
    return filesys_bios_call2(FSYS_OPEN, (u32)path, flags);
}

int filesys_read(int fd, void *dst, u32 len)
{
    if (fd < 0 || (!dst && len)) return -1;
    return filesys_bios_call3(FSYS_READ, (u32)fd, (u32)dst, len);
}

int filesys_write(int fd, const void *src, u32 len)
{
    if (fd < 0 || (!src && len)) return -1;
    return filesys_bios_call3(FSYS_WRITE, (u32)fd, (u32)src, len);
}

int filesys_seek(int fd, s32 offset, int whence)
{
    if (fd < 0) return -1;
    return filesys_bios_call3(FSYS_SEEK, (u32)fd, (u32)offset, (u32)whence);
}

int filesys_close(int fd)
{
    if (fd < 0) return -1;
    return filesys_bios_call1(FSYS_CLOSE, (u32)fd);
}

int filesys_save_file(const char *path, const void *src, u32 len)
{
    int fd = filesys_open(path, FILESYS_OPEN_SAVE);
    int rc;
    if (fd < 0) return fd;
    rc = filesys_write(fd, src, len);
    if (rc >= 0 && (u32)rc != len) rc = -31;
    {
        int close_rc = filesys_close(fd);
        if (rc >= 0 && close_rc < 0) rc = close_rc;
    }
    return rc < 0 ? rc : 0;
}

int filesys_load_file(const char *path, void *dst, u32 cap, u32 *len_out)
{
    int fd = filesys_open(path, FILESYS_OPEN_READ);
    int rc;
    u32 total = 0;
    if (fd < 0) return fd;
    while (total < cap) {
        rc = filesys_read(fd, (u8 *)dst + total, cap - total);
        if (rc < 0) {
            filesys_close(fd);
            return rc;
        }
        if (rc == 0) break;
        total += (u32)rc;
    }
    rc = filesys_close(fd);
    if (rc < 0) return rc;
    if (len_out) *len_out = total;
    return 0;
}

const char *filesys_strerror(int rc)
{
    switch (rc) {
    case 0: return "OK";
    case -1: return "invalid argument";
    case -15: return "not found";
    case -17: return "not file or path type mismatch";
    case -19: return "path/device unavailable";
    case -24: return "bad file mode";
    case -25: return "bad seek";
    case -28: return "unsupported operation";
    case -30: return "out of BIOS heap";
    case -31: return "short I/O";
    case -32: return "already exists";
    case -45: return "device unavailable";
    default: return "BIOS filesystem error";
    }
}
