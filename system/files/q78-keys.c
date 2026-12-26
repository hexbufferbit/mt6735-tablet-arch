/* q78-keys: power + volume-down takes a screenshot, power + volume-up puts the last two apps side by side (so does a
 * letter written to /run/q78-cmd). Power alone: one press screen off/on (everything keeps running), two presses sleep,
 * holding it opens the menu of q78-navbar. The press that ends sleep only lights the screen (the letter w does it too). The volume keys are passed on unchanged.
 * While the screen is off: a double tap lights it, and after a chosen time on battery the tablet goes to sleep by itself
 * (ideas from omamobile's omamobile-doubletap and omamobile-sleepd, MIT). Both are chosen with letters too and kept in /var/lib/q78/keys.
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
static const int EXTRA[] = { KEY_LEFTMETA, KEY_LEFTALT, KEY_TAB, KEY_LEFT, KEY_RIGHT, KEY_ESC, KEY_A, KEY_W, KEY_F4, KEY_UP, KEY_LEFTCTRL, KEY_LEFTSHIFT, KEY_V, KEY_M };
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
	if (!strchr("sbehrxf[]zomwvVqn", c) || fork()) return;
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
	case 'n': press(KEY_LEFTMETA, KEY_M, 0); break;	/* the top bar's page, up or down */
	case 'f': press(KEY_LEFTMETA, KEY_UP, 0); break;
	case 'v': press(KEY_LEFTCTRL, KEY_V, 0); break;
	case 'V': key(KEY_LEFTSHIFT, 1); press(KEY_LEFTCTRL, KEY_V, 0); key(KEY_LEFTSHIFT, 0); break;	/* paste in a terminal */
	case 'q': run("COLUMNS=400 systemd-inhibit --list --no-legend --no-pager | grep -E '[ :]sleep[ :].* block' || exec systemctl suspend"); break;	/* asleep by itself: not while something asks to stay awake */
	}
	_exit(0);
}
/* what happens while the screen is off */
#define CONF "/var/lib/q78/keys"
static const int MINUTES[] = { 0, 5, 15, 30, 60 };	/* letters 0 to 4 */
static long MIN = 60000, LOOK = 30000;	/* ms; Q78_TEST=1 makes both 3 s and leaves the cable out */
static int tap2 = 1, nap;	/* double tap on/off; which of MINUTES */
static void load(void) { FILE *f = fopen(CONF, "re"); if (f) { if (fscanf(f, "doubletap %d nap %d", &tap2, &nap) != 2 || nap < 0 || nap > 4) tap2 = 1, nap = 0; fclose(f); } }
static void keep(void)
{
	FILE *f; mkdir("/var/lib/q78", 0755); f = fopen(CONF ".new", "we");
	if (!f) return;
	fchmod(fileno(f), 0644); fprintf(f, "doubletap %d nap %d\n", tap2, nap); fclose(f); rename(CONF ".new", CONF);
}
static long word(const char *p) { char b[32] = ""; int f = open(p, O_RDONLY | O_CLOEXEC); if (f < 0) return -1; if (read(f, b, 31) < 0) *b = 0; close(f); return *b >= '0' && *b <= '9' ? atol(b) : *b; }
/* music plays, the cable is in, or the network is busy (a download): not the moment to sleep */
static int busy(void)
{
	static long old; char p[80]; long n = 0; int i, b = 0;
	for (i = 0; i < 4; i++) { snprintf(p, sizeof p, "/proc/asound/card0/pcm%dp/sub0/status", i); if (word(p) == 's') b = 1; }	/* "state: RUNNING", else "closed" */
	if (MIN == 60000 && word("/sys/class/power_supply/usb/online") > 0) b = 1;
	n = word("/sys/class/net/wlan0/statistics/rx_bytes") + word("/sys/class/net/wlan0/statistics/tx_bytes");
	if (old && n - old > 30 * 20000L) b = 1;	/* over 20 kB/s in the last 30 s */
	old = n; return b;
}
struct tap { long down, up; int x, y, ux, uy; };
static int doubled(struct tap *t, const struct input_event *e)
{
	if (e->type == EV_ABS && e->code == ABS_MT_POSITION_X) t->x = e->value;
	else if (e->type == EV_ABS && e->code == ABS_MT_POSITION_Y) t->y = e->value;
	else if (e->type == EV_KEY && e->code == BTN_TOUCH) {
		if (e->value) t->down = now();
		else if (t->down) {
			int shortly = now() - t->down < 300, near = (t->ux < 0 || abs(t->x - t->ux) < 150) && (t->uy < 0 || abs(t->y - t->uy) < 150), second = t->up && t->down - t->up < 400;
			t->down = 0; t->up = shortly ? now() : 0; t->ux = t->x; t->uy = t->y;
			if (shortly && second && near) { t->up = 0; return 1; }
		}
	}
	return 0;
}
int main(void)
{
	static const int K[3] = { KEY_POWER, KEY_VOLUMEDOWN, KEY_VOLUMEUP };
	int down[3] = { 0 }, sent[3] = { 0 }, combo = 0, i, n;
	struct pollfd p[4] = { { find("mtk-pmic-keys"), POLLIN }, { find("mt6779-keypad"), POLLIN }, { -1, POLLIN }, { -1, POLLIN } };
	struct tap tp = { 0 }; long dark = 0, look = 0; const char *touch = getenv("Q78_TOUCH") ?: "silead_ts";
	long t0 = 0, hold = 0, last = 0, asleep = skew(), woke = -9999, zz = 0; int menu = 0; char b[8];
	struct uinput_setup s = { .id = { .bustype = BUS_VIRTUAL, .vendor = 0x78, .product = 1 }, .name = "Q78 keys" };
	struct input_event e;

	signal(SIGCHLD, SIG_IGN); load(); if (getenv("Q78_TEST")) MIN = LOOK = 3000;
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
		if ((tap2 || nap) && (!next || wait > 1500)) wait = 1500;	/* how soon it notices that the screen went off */
		n = poll(p, 4, wait);
		if (tap2 || nap || dark) {
			int off = !screen_on();
			if (off && !dark) {
				dark = now(); look = dark + LOOK; busy(); tp = (struct tap){ .x = -1, .y = -1 };	/* a place is told only when it changes: -1 not known yet */
				if (tap2) p[3].fd = find(touch);	/* read only in the dark, so that touches cost nothing here otherwise */
			} else if (!off && dark) {
				dark = 0; if (p[3].fd >= 0) close(p[3].fd), p[3].fd = -1;
			}
			if (dark && nap && now() >= look) {
				look = now() + LOOK;
				if (!busy() && now() - dark >= MINUTES[nap] * MIN) dark = now(), command('q');
			}
		}
		if (n > 0 && p[3].revents) {
			while (poll(&p[3], 1, 0) > 0 && read(p[3].fd, &e, sizeof e) == sizeof e) if (doubled(&tp, &e)) { command('w'); break; }
			if (p[3].revents & (POLLERR | POLLHUP)) close(p[3].fd), p[3].fd = -1;
			if (!p[0].revents && !p[1].revents && !p[2].revents) continue;
		}
		if (n == 0) {
			if (t0 && now() >= t0 + WAIT) {	/* the second key did not come */
				for (i = 1; i < 3; i++) if (down[i] && !sent[i]) { key(K[i], 1); sent[i] = 1; }
				t0 = 0;
			}
			if (hold && now() >= hold) { hold = 0; menu = 1; command('m'); }
			continue;
		}
		if (skew() - asleep > 300) asleep = skew(), woke = now(), last = 0;
		if (p[2].revents) { if (read(p[2].fd, b, sizeof b) > 0) { if (*b == 'z') zz = now(); if (*b == 'T' || *b == 't') tap2 = *b == 'T', dark = 0, keep(); else if (*b >= '0' && *b <= '4') nap = *b - '0', keep(); else command(*b); } continue; }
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
