/* q78-keys: power + volume-down takes a screenshot, power + volume-up puts the last two apps side by side (so does a
 * letter written to /run/q78-cmd). Power alone: one press screen off/on (everything keeps running), two presses sleep,
 * holding it opens the menu of q78-navbar. The press that ends sleep only lights the screen (the letter w does it too). The volume keys are passed on unchanged.
 * The key devices are grabbed, so a screenshot neither changes the volume nor blanks the screen. If this program
 * stops, the kernel drops the grab and the keys work as usual. */
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define WAIT 180	/* ms the first key waits for the second */
#define TWICE 450	/* ms between two presses of power that mean sleep */
#define HOLD 650	/* ms of holding power that open the menu */
static int ui;
static long now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static void ev(int t, int c, int v) { struct input_event e = { .type = t, .code = c, .value = v }; if (write(ui, &e, sizeof e) < 0) exit(1); }
static void key(int c, int v) { ev(EV_KEY, c, v); ev(EV_SYN, SYN_REPORT, 0); }
static long skew(void) { struct timespec b; clock_gettime(CLOCK_BOOTTIME, &b); return b.tv_sec * 1000 + b.tv_nsec / 1000000 - now(); }	/* grows by the time spent asleep */
static int find(const char *want)
{
	char p[300], n[64]; struct dirent *d; DIR *D = opendir("/dev/input"); int f;
	while (D && (d = readdir(D))) {
		if (strncmp(d->d_name, "event", 5)) continue;
		snprintf(p, sizeof p, "/dev/input/%s", d->d_name); f = open(p, O_RDONLY | O_CLOEXEC);
		if (f >= 0 && ioctl(f, EVIOCGNAME(sizeof n), n) > 0 && !strcmp(n, want)) { closedir(D); return f; }
		if (f >= 0) close(f);
	}
	return -1;
}

/* Window commands: one letter each. They come from the same virtual device as the real keys; it has too few keys to count
 * as a keyboard, so the on-screen keyboard stays in use. */
static const int EXTRA[] = { KEY_LEFTMETA, KEY_LEFTALT, KEY_TAB, KEY_LEFT, KEY_RIGHT, KEY_ESC, KEY_A, KEY_W, KEY_F4, KEY_UP };
static void press(int mod, int c, int ms) { if (mod) key(mod, 1), usleep(20000); key(c, 1); usleep(20000); key(c, 0); if (mod) usleep(20000), key(mod, 0); usleep(ms * 1000); }
static int screen_on(void)
{
	char b[8] = ""; int f = open("/sys/class/drm/card0-DSI-1/dpms", O_RDONLY | O_CLOEXEC);
	if (f < 0) return 1;
	if (read(f, b, 7) < 0) *b = 0;
	close(f); return strncmp(b, "Off", 3) != 0;
}
static void run(const char *c) { signal(SIGCHLD, SIG_DFL); if (system(c)) fprintf(stderr, "failed: %s\n", c); }
static void command(char c)
{
	if (!strchr("sbehrxf[]zomw", c) || fork()) return;
	switch (c) {
	case 'z': usleep(300000); if (screen_on()) press(0, KEY_POWER, 700); run("systemctl suspend"); break;
	case 'w': usleep(300000); if (!screen_on()) press(0, KEY_POWER, 0); break;
	case 'o': if (screen_on()) press(0, KEY_POWER, 0); break;
	case 'm': if (!screen_on()) press(0, KEY_POWER, 400); run("pkill -USR1 -f '^/usr/bin/python3 /usr/bin/q78-navbar'"); break;
	case 's': press(KEY_LEFTMETA, KEY_LEFT, 600); press(KEY_LEFTALT, KEY_TAB, 900); press(KEY_LEFTMETA, KEY_RIGHT, 0); break;
	case '[': press(KEY_LEFTMETA, KEY_LEFT, 0); break;
	case ']': press(KEY_LEFTMETA, KEY_RIGHT, 0); break;
	case 'b': press(KEY_LEFTALT, KEY_LEFT, 0); break;
	case 'e': press(0, KEY_ESC, 0); break;
	case 'h': press(KEY_LEFTMETA, KEY_A, 0); break;
	case 'r': press(KEY_LEFTMETA, KEY_W, 0); break;
	case 'x': press(KEY_LEFTALT, KEY_F4, 0); break;
	case 'f': press(KEY_LEFTMETA, KEY_UP, 0); break;
	}
	_exit(0);
}
int main(void)
{
	static const int K[3] = { KEY_POWER, KEY_VOLUMEDOWN, KEY_VOLUMEUP };
	int down[3] = { 0 }, sent[3] = { 0 }, combo = 0, i, n;
	struct pollfd p[3] = { { find("mtk-pmic-keys"), POLLIN }, { find("mt6779-keypad"), POLLIN }, { -1, POLLIN } };
	long t0 = 0, hold = 0, last = 0, asleep = skew(), woke = -9999, zz = 0; int menu = 0; char b[8];
	struct uinput_setup s = { .id = { .bustype = BUS_VIRTUAL, .vendor = 0x78, .product = 1 }, .name = "Q78 keys" };
	struct input_event e;

	signal(SIGCHLD, SIG_IGN);
	if (p[0].fd < 0 || p[1].fd < 0) return fprintf(stderr, "no key device\n"), 1;
	ui = open("/dev/uinput", O_WRONLY | O_CLOEXEC);
	if (ui < 0) return perror("uinput"), 1;
	ioctl(ui, UI_SET_EVBIT, EV_KEY); for (i = 0; i < 3; i++) ioctl(ui, UI_SET_KEYBIT, K[i]); for (i = 0; i < (int)(sizeof EXTRA / sizeof *EXTRA); i++) ioctl(ui, UI_SET_KEYBIT, EXTRA[i]);
	if (ioctl(ui, UI_DEV_SETUP, &s) || ioctl(ui, UI_DEV_CREATE)) return perror("uinput"), 1;
	umask(0); unlink("/run/q78-cmd"); if (!mkfifo("/run/q78-cmd", 0622)) p[2].fd = open("/run/q78-cmd", O_RDWR | O_CLOEXEC);
	sleep(1); if (ioctl(p[0].fd, EVIOCGRAB, 1) || ioctl(p[1].fd, EVIOCGRAB, 1)) return perror("grab"), 1;
	for (;;) {
		long next = t0 ? t0 + WAIT : 0; int wait;
		if (hold && (!next || hold < next)) next = hold;
		wait = next ? next - now() : -1; if (next && wait < 0) wait = 0;
		if (poll(p, 3, wait) == 0) {
			if (t0 && now() >= t0 + WAIT) {	/* the second key did not come */
				for (i = 1; i < 3; i++) if (down[i] && !sent[i]) { key(K[i], 1); sent[i] = 1; }
				t0 = 0;
			}
			if (hold && now() >= hold) { hold = 0; menu = 1; command('m'); }
			continue;
		}
		if (skew() - asleep > 300) asleep = skew(), woke = now(), last = 0;
		if (p[2].revents) { if (read(p[2].fd, b, sizeof b) > 0) { if (*b == 'z') zz = now(); command(*b); } continue; }
		n = read(p[p[0].revents ? 0 : 1].fd, &e, sizeof e); if (n != sizeof e) return 1;
		if (e.type != EV_KEY || e.value == 2) continue;
		for (i = 0; i < 3 && K[i] != e.code; i++) ;
		if (i == 3) continue;
		if (e.value) {
			down[i] = 1;
			if (combo) continue;
			if (i == 0 && zz && woke < zz && now() - zz < 10000) { menu = 1; continue; }	/* on its way to sleep: more presses must not light the screen or ask for sleep again (this clock stands still while asleep) */
			if (i == 0 && now() - woke < 2000) { menu = 1; continue; }	/* it woke the tablet */
			if (i == 0) hold = now() + HOLD, menu = 0;
			for (n = 1; n < 3; n++) if ((i == 0 || i == n) && down[0] && down[n] && !sent[0] && !sent[n]) combo = n;
			if (combo) t0 = hold = 0; else t0 = now();
			if (combo == 1 && !fork()) { execl("/usr/bin/q78-screenshot", "q78-screenshot", (char *)0); _exit(1); }
			if (combo == 2) command('s');
		} else {
			if (i == 0) {
				hold = 0;
				if (!combo && !menu && down[0]) {
					if (last && now() - last < TWICE) last = 0, zz = now(), command('z');
					else last = now(), key(KEY_POWER, 1), key(KEY_POWER, 0);
				}
			} else if (!combo && down[i]) { if (!sent[i]) key(K[i], 1); key(K[i], 0); }
			down[i] = sent[i] = 0;
			if (!down[0] && !down[1] && !down[2]) combo = 0, t0 = 0;
		}
	}
}
