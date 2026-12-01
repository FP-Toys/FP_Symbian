/* FP_Symbian (2026). EPL-1.0. sys/statvfs.h, which Open C's headers do not have: phehost's common/dir.c includes it
 * (and on Symbian does not call statvfs). The declaration only. */
#ifndef FP_SYS_STATVFS_H
#define FP_SYS_STATVFS_H
struct statvfs { unsigned long f_bsize, f_frsize, f_blocks, f_bfree, f_bavail, f_files, f_ffree, f_favail, f_fsid,
	f_flag, f_namemax; };
int statvfs(const char* path, struct statvfs* buf);
#endif
