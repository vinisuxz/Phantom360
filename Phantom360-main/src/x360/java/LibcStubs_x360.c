/* LibcStubs_x360.c -- process-control symbols newlib's reent layer references but
 * the XSDK libc does not provide. The Xbox 360 title has no processes: each stub
 * fails with the errno the real call would set when unsupported. */
#include <errno.h>
#include <sys/types.h>

int fork(void) { errno = ENOSYS; return -1; }
int execve(const char *path, char *const argv[], char *const envp[])
{
	(void)path; (void)argv; (void)envp;
	errno = ENOSYS;
	return -1;
}
pid_t wait(int *status) { (void)status; errno = ECHILD; return -1; }

#include <sys/times.h>
clock_t times(struct tms *buf)
{
	if (buf) { buf->tms_utime = buf->tms_stime = buf->tms_cutime = buf->tms_cstime = 0; }
	errno = ENOSYS;
	return (clock_t)-1;
}
