/* q78-drive : one folder of the tablet is also a USB drive that any computer shows by itself (Finder knows nothing of MTP).
 * A drive can belong to only one side at a time, so the image changes hands:
 *   the computer has set up the cable  -> unmounted here, put into the drive's slot
 *   ejected there, or the cable is out -> taken out of the slot, mounted here as ~/Shared
 * Without a cable it sleeps until the kernel reports a change; with one it looks every 2 s (an eject is not reported).
 * aarch64-linux-musl-gcc -O2 -static -Wall -s -o q78-drive q78-drive.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <glob.h>
#include <time.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>

static const char *IMG = "/home/.q78/drive.img", *MNT = "/home/tablet/Shared";
static char lun[256], state[256];

static int rd(const char *p, char *b, int n)
{
	int f = open(p, O_RDONLY | O_CLOEXEC), r = f < 0 ? -1 : read(f, b, n - 1);
	if (f >= 0) close(f);
	b[r > 0 ? r : 0] = 0; b[strcspn(b, "\n")] = 0;
	return r;
}
static int slot(const char *name, const char *v)
{
	char p[300]; int f, r;
	snprintf(p, sizeof p, "%s/%s", lun, name);
	if ((f = open(p, O_WRONLY | O_CLOEXEC)) < 0) return -1;
	r = write(f, v, strlen(v)); close(f);
	return r < 0 ? -1 : 0;
}
static int in_slot(void) { char p[300], b[300]; snprintf(p, sizeof p, "%s/file", lun); rd(p, b, sizeof b); return b[0] != 0; }
static int mounted(void) { struct stat a, b; return !stat(MNT, &a) && !stat("/home/tablet", &b) && a.st_dev != b.st_dev; }
static void flush(void) { int f = open(IMG, O_RDWR | O_CLOEXEC); if (f >= 0) { fsync(f); close(f); } }
static int first(const char *pat, char *out, int n)
{
	glob_t g; int r = glob(pat, 0, 0, &g);
	if (!r) snprintf(out, n, "%s", g.gl_pathv[0]);
	globfree(&g); return r;
}

/* to the computer; 0 = done. A file still open here keeps the drive here: tried again until it is closed */
static int give(void)
{
	static int told;
	if (mounted() && umount(MNT)) { if (!told++) printf("a file in %s is still open, the computer gets the drive when it is closed\n", MNT); return -1; }
	told = 0; flush();
	if (slot("file", IMG)) { perror("drive slot"); return -1; }
	printf("the computer has the drive\n"); return 0;
}
/* back to the tablet */
static void take(void)
{
	char c[600];
	if (in_slot() && slot("forced_eject", "1") && slot("file", "\n")) perror("eject");
	if (in_slot()) return;		/* never on both sides at once */
	flush();
	if (mounted()) return;
	snprintf(c, sizeof c, "mount -t exfat -o loop,offset=1048576,uid=1000,gid=1000,umask=022,noatime,nosuid,nodev %s %s && fstrim %s", IMG, MNT, MNT);
	printf(system(c) ? "could not mount the drive\n" : "the tablet has the drive\n");
}

int main(void)
{
	char s[64]; int given, done, f; time_t gone = 0; const char *e = getenv("Q78_STATE");
	setvbuf(stdout, 0, _IOLBF, 0);
	if (first("/sys/kernel/config/usb_gadget/*/functions/mass_storage.0/lun.0", lun, sizeof lun)) lun[0] = 0;
	if (e) snprintf(state, sizeof state, "%s", e); else if (first("/sys/class/udc/*/state", state, sizeof state)) state[0] = 0;
	given = done = lun[0] && in_slot();
	if (!given) take();
	if (!lun[0] || !state[0]) { printf("no drive slot on the cable\n"); return 0; }
	for (;;) {
		if ((f = open(state, O_RDONLY | O_CLOEXEC)) < 0) return 1;
		int n = read(f, s, sizeof s - 1), out; s[n > 0 ? n : 0] = 0;
		out = !strncmp(s, "not attached", 12);
		if (!out) gone = 0; else if (!gone) gone = time(0);
		if (given && !in_slot()) { printf("ejected\n"); given = 0; take(); }
		if (out && time(0) - gone >= 3) { done = 0; if (given) { printf("cable out\n"); given = 0; take(); } }
		if (!done && !strncmp(s, "configured", 10) && !give()) given = done = 1;
		struct pollfd p = { f, POLLPRI | POLLERR, 0 };
		poll(&p, 1, out && !given && !done && !e ? -1 : out ? 1000 : 2000);
		close(f);
	}
}
