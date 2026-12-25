# Doing this on your own MT6735 / MT6737 device

This is the order of work that led to a daily-usable tablet, with the file in this repository that belongs to each step. It is a
route, not an installer: every board differs in panel, touch chip, PMIC wiring and boot loader. Expect weeks, not an evening.

You need: a computer with Docker and Python 3, a USB cable, [mtkclient](https://github.com/bkerler/mtkclient), `fastboot`, and a
device whose boot loader is unlocked (or can be unlocked with mtkclient).

## 0. Rules that kept this tablet alive

- **Back up every partition before anything else** and keep the copy off the device.
- **Never write** `nvdata`, `nvram`, `protect1`, `protect2`, `proinfo`. They hold the IMEI and the radio calibration.
- **Test kernels from RAM** (`fastboot boot`, here `tools/ramboot.py`). Do not write an untested kernel, and do not test through
  `reboot recovery`: a kernel that hangs there leaves no easy way back.
- Keep one known-good boot image at hand. `tools/recover.sh` shows the pattern: `try` starts it from RAM, `kernel` writes it.
- Change one thing per test. Keep a serial or USB console until the very end.

## 1. Back up and learn the device (still on Android)

1. Dump all partitions with mtkclient (`mtk rl <folder>`), plus the partition table. Check the sizes and keep checksums.
2. Write down what the hardware is. Useful sources on a running Android: `dmesg`, `/proc/cmdline`, `/sys/bus/i2c/devices`,
   `/sys/class/power_supply`, `/proc/interrupts`, `getprop`, and the vendor kernel sources for the board if they exist.
   What you need to know in the end: panel and its init sequence, touch chip and its firmware, PMIC, battery and charger, the
   GPIOs of keys/backlight/amplifier, the audio path, sensors, Wi-Fi/Bluetooth chip and its firmware files.
3. Copy the vendor firmware you will need later out of Android: touch firmware, Wi-Fi/Bluetooth firmware, the Wi-Fi and
   Bluetooth calibration files. They are not in this repository.

## 2. A kernel that starts

1. Base: the MT6735 mainline work, <https://gitlab.com/mt6735-mainline>. `kernel/q78.patch` is what this tablet carries on top of
   a kernel.org release (it contains that work plus this tablet's changes); `kernel/q78.config` is the configuration.
2. Most stock boot loaders of this SoC are 32-bit and cannot start an arm64 kernel. Two small projects solve that, both used
   here (`kernel/build/build.sh`, `pack.sh`):
   - [zimage64](https://gitlab.com/sleirsgoevy/zimage64) wraps the arm64 `Image` + device tree so a 32-bit loader can start it;
   - [mt6735-smp-fix](https://gitlab.com/mt6735-mainline/mt6735-smp-fix) is a payload that brings up the other three cores
     (the firmware's PSCI is broken). See also [bootshim](https://gitlab.com/mt6735-mainline/bootshim).
3. Start with a tiny system inside the kernel (busybox + `kernel/init`), a framebuffer console and USB serial. `build.sh` shows
   the options that were switched off to get a first small kernel. `kernel/build/mk64.py` puts the wrapped kernel into an Android
   boot header for a RAM boot.
4. Start it from RAM. If your loader hangs with a current `fastboot` (this one does, on `getvar is-userspace`), use
   `tools/mini_fastboot.py` / `tools/ramboot.py`.
5. Nothing on the screen? `kernel/debug` has an early console and a recorder that keeps "what did each core do last" in memory
   over a restart (`q78-hb.c`).

## 3. One device at a time

Write your device tree from `kernel/mt6735m-newos-q78.dts` and bring up, in this order: storage, display, touch, USB gadget,
PMIC and regulators, battery/charger, GPU, Wi-Fi/Bluetooth, sound, sleep. For each, the driver used here:

| Device | Where | Note |
|---|---|---|
| Panel | `kernel/drivers/q78-panel.c` | init sequence is board specific; red/blue were swapped on this panel |
| Touch | mainline `silead` + your firmware | then calibrate, see `61-q78-touch.rules` and `tools/test/cal.py` |
| Battery, charger | `kernel/drivers/q78-battery.c` | the level table comes from the vendor kernel's battery profile |
| CPU frequency | `kernel/drivers/q78-cpufreq.c` | |
| Deep sleep | `kernel/drivers/q78-spm.c` | the last and hardest part |
| Restart, power off | `kernel/drivers/q78-restart.c` | |
| Speaker | `kernel/drivers/q78-audio.c` | playback only; keep it at 16-bit |
| Wi-Fi, Bluetooth | `kernel/connectivity` | vendor driver adapted to a current kernel; needs your firmware + calibration |

`docs/how-it-works.md`, section "Things that cost time to find", lists the traps (a clock that blanks the panel, a watchdog
interrupt that restarts the board, USB that is dead after sleep, and more). Read it before each step.

## 4. A system without touching the tablet's storage ("test mode")

The start program asks the computer for a disk over USB when it finds no system on the tablet. `system/disk.py` serves an image
file; `kernel/drivers/usbdisk.c` is the tablet's side. So the whole Arch system lives in a file on the computer, the kernel
starts from RAM, and a failed experiment costs one restart.

- `system/root1.sh` installs the package set (`pkgs.txt`) from Arch Linux ARM into a Docker volume, `root2.sh`/`root3.sh` turn
  it into the tablet's system, `image.sh` makes the test image, `all.sh` runs them in order.
- `tools/start-test-system.sh` restarts a running tablet into fastboot and starts the test system; `tools/t` is its shell.
- The test system must not go to sleep: its disk is the cable, so it never wakes (`systemctl mask --runtime sleep.target`).

## 5. Make it a tablet

Everything in `system/files`, packaged by `system/pkg/build-tablet.sh` as one pacman package (`q78-tablet`): bottom bar and home
screen, keys, rotation, on-screen keyboard, USB modes, sound and touch calibration, restore points before updates, a self-check
(`q78-check`) that lists what is missing. Take the parts you want; most are plain Python or shell and not tied to this board.

## 6. Install

Only when the test system does everything you need:

1. `system/install.sh boot` writes **only the kernel**. Start the tablet without the computer once and confirm it comes up.
2. `system/install.sh erase-android` gives the former Android partitions (four of them here) to one btrfs volume and
   copies the system there. This is the step without a way back, apart from your backup.
3. Leave the modem and calibration partitions alone.

## 7. Updates

- `kernel/build/q78-kernel-update` takes the newest stable kernel, merges this tablet's files into it three-way (`merge.py`),
  builds, checks the configuration, and makes a signed package. It stops when the drivers no longer fit.
- The tablet gets the package from its own small repository (`[q78]` in `pacman.conf`) or over the cable (`tools/c`), and takes
  a btrfs restore point before every change (`q78-snapshot`, `q78-rollback`).
- Generate your own keys: one for signing packages, one for the cable login. The published scripts expect them, none is here.

## What you will not get from here

Mobile data/calls and cameras have no drivers; the microphone is not implemented; secure boot is assumed off.
