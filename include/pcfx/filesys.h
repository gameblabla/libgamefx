/*
        libpcfx -- BIOS-backed PC-FX backup-memory filesystem

Copyright (C) 2026

# This code is licensed to you under the terms of the MIT license;
# see file LICENSE for details.
*/

/*
 * High-level access to the PC-FX BIOS filesystem.
 *
 * Unlike bkupmem.h, this interface never exposes the raw BackupRAM FAT.  The
 * BIOS owns formatting, directory updates and file commits, so the same calls
 * work with internal BackupRAM, an external FX-BMP/card, and PC-FXGA.
 */

#ifndef _LIBPCFX_FILESYS_H_
#define _LIBPCFX_FILESYS_H_

#include <pcfx/types.h>

#define FILESYS_PATH_INTERNAL "/SRAM"
#define FILESYS_PATH_EXTERNAL "/CARD"

#define FILESYS_OPEN_READ      0x00000001UL
#define FILESYS_OPEN_WRITE     0x00000002UL
#define FILESYS_OPEN_APPEND    0x00000008UL
#define FILESYS_OPEN_CREATE    0x00000200UL
#define FILESYS_OPEN_TRUNCATE  0x00000400UL
#define FILESYS_OPEN_EXCL      0x00000800UL

#define FILESYS_OPEN_READWRITE (FILESYS_OPEN_READ | FILESYS_OPEN_WRITE)
#define FILESYS_OPEN_SAVE      (FILESYS_OPEN_READ | FILESYS_OPEN_WRITE | \
                                FILESYS_OPEN_CREATE | FILESYS_OPEN_TRUNCATE)

#define FILESYS_SEEK_SET 0
#define FILESYS_SEEK_CUR 1
#define FILESYS_SEEK_END 2

#define FILESYS_ERR_NOT_FOUND          (-15)
#define FILESYS_ERR_PATH_UNAVAILABLE   (-19)
#define FILESYS_ERR_ALREADY_EXISTS     (-32)
#define FILESYS_ERR_DEVICE_UNAVAILABLE (-45)

/* Initialise the BIOS filesystem dispatcher.  `heap` is BIOS scratch space,
 * not a staging copy of BackupRAM; provide at least 1024 bytes and keep it
 * allocated for as long as filesystem calls may be made. */
int filesys_init(void *heap, u32 heap_size);
int filesys_format(const char *path);
int filesys_mkdir(const char *path);
/* Free bytes on the volume holding `path` (e.g. FILESYS_PATH_EXTERNAL), and
 * its allocation unit in bytes (BIOS calls 5 and 6).  Both check the medium
 * first: negative when it is missing or unformatted (-29), -19 when nothing
 * is mounted there.  A file of n bytes takes n rounded up to whole units.
 * BIOS v1.01 doubles both values on a volume with 128 sectors per cluster;
 * the BIOS's own formats never use that. */
int filesys_diskfree(const char *path);
int filesys_getblocks(const char *path);
int filesys_remove(const char *path);
int filesys_open(const char *path, u32 flags);
int filesys_read(int fd, void *dst, u32 len);
int filesys_write(int fd, const void *src, u32 len);
int filesys_seek(int fd, s32 offset, int whence);
int filesys_close(int fd);

/* Convenience helpers.  `filesys_save_file` writes an entire file and commits
 * it on close.  `filesys_load_file` reads up to `cap` bytes and returns the
 * byte count through len_out when non-NULL. */
int filesys_save_file(const char *path, const void *src, u32 len);
int filesys_load_file(const char *path, void *dst, u32 cap, u32 *len_out);
const char *filesys_strerror(int rc);

#endif
