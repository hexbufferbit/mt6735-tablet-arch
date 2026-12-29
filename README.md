# Arch Linux on an MT6735M Android tablet (NewOS Q78)

A no-name 8" Android tablet (MediaTek MT6735M) that now runs **Arch Linux ARM, 64-bit, on a current mainline kernel (7.4)** with the
Phosh touch shell. Android is gone from the device; the kernel is rebuilt from kernel.org sources by one script and updated with
`pacman -Syu` like any other package.

This repository is a write-up plus the code that came out of it: the device tree, the drivers that had to be written, the kernel
patch, the scripts that build the system image, and the small programs that make it usable as a tablet. It is published so that
people with this or a similar MT6735/MT6737 device have something to start from. **It is not a ready-to-flash image.**

![On-screen keyboard in the terminal](docs/keyboard.jpg)

## The device

| | |
|---|---|
| SoC | MediaTek MT6735M, 4 x Cortex-A53, up to 988 MHz |
| Memory | 3 GB |
| GPU | Mali-T720 (Panfrost) |
| Screen | 800 x 1280 DSI panel |
| PMIC | MT6328 |
| Touch | Silead GSL1688 |
| Wi-Fi / Bluetooth | MediaTek combo chip of the SoC (vendor driver, ported) |
| Motion sensor | MSA311 |

## What works

| Works | Notes |
|---|---|
| Display, GPU acceleration | Panfrost; panel driver in `kernel/drivers/q78-panel.c` |
| Touch, 5 fingers | mainline `silead` driver + a calibration matrix (see below) |
| Wi-Fi, Bluetooth | vendor connectivity driver ported to mainline (`kernel/connectivity`) |
| Speaker | own ALSA driver `q78-audio.c`, playback only, 16-bit |
| Battery, charging, charging screen when off | `q78-battery.c` |
| CPU frequency scaling, deep sleep | `q78-cpufreq.c`, `q78-spm.c` |
| Power and volume keys, screenshot chord | `system/files/q78-keys.c` |
| Auto-rotation | `iio-sensor-proxy` + `q78-rotate` |
| SD card | mainline `mtk-sd` |
| USB to a computer | a drive that comes up by itself + MTP + network (`q78-usb`, `q78-drive`, `umtprd`) |
| System updates | `pacman -Syu`, with btrfs restore points before every change |

| Does not work | |
|---|---|
| SIM / mobile data | no mainline driver for this modem |
| Cameras | no driver |
| Microphone / audio capture | not implemented in `q78-audio.c` |
| 32-bit audio | broken in `q78-audio.c` (overflows above half scale); PipeWire is pinned to 16-bit |

Not tested yet: charging from a completely empty battery, a wall charger, the USB drive and MTP against Windows and Linux, the rollback and recovery scripts.

## How it starts

The stock boot loader (LK) loads one `boot` image: kernel + device tree + a tiny start program (`kernel/init`). That program shows
the charging screen or the boot animation and mounts a btrfs volume that spans the former Android partitions. If there is no such
volume it asks the computer on the USB cable for a disk. That is the **test mode**: a whole system served from an image file on the
computer, started from RAM, nothing written to the tablet. Almost all development happened there.

## What is in this repository

| Folder | Content | Called this in the scripts and docs |
|---|---|---|
| `kernel/q78.patch`, `q78.config` | changes to the public kernel tree, kernel options | `kup/` |
| `kernel/mt6735m-newos-q78.dts` | the device tree | `mainline/k/` |
| `kernel/drivers` | drivers written for this tablet: audio, battery, cpufreq, panel, restart, sleep (SPM), USB disk for the test mode | `mainline/k/drv` |
| `kernel/connectivity` | Wi-Fi/Bluetooth driver from the vendor kernel, adapted | `conn/port` |
| `kernel/debug` | early console, a "what did the cores do before the freeze" recorder | `mainline/k/dbg` |
| `kernel/build` | `q78-kernel-update`: newest stable kernel + these drivers -> signed pacman package | `kup/` |
| `system/` | scripts that build the Arch image and install it | `a64/` |
| `system/files` | the tablet's own programs and settings (see next section) | `a64/files` |
| `system/pkg` | the `q78-tablet` package: update channel, restore points, checks | `a64/pkg` |
| `tools/` | a small fastboot client that this boot loader tolerates, RAM boot, test helpers | top level, `boot/`, `ssh/`, `ssh/tmp/`, `usb/` |
| `docs/porting-guide.md` | **start here if you want to do this yourself**: the steps in order, with the file for each | |
| `docs/how-it-works.md` | the working notes: every problem that cost time and how it was solved | |
| `docs/recovery.md` | what to do when it does not start | |

The scripts are published **as they are used on one machine**: they still carry the folder names of the right-hand column and expect
a Docker image, volumes and tools set up as on that machine. Read them as a precise record of what was done, not as an installer.

## The tablet layer (`system/files`)

Phosh alone was not enough on an 800 x 1280 screen with three hardware keys, so a few small programs were added:

- **`q78-navbar`** (Python, GTK layer-shell): bottom bar with Back / Home / open apps / keyboard, with
  a home page after dwm and dmenu (status line, search, one list of apps), every app always full screen,
  a Paste / Emoji / Hide row over the keyboard, "Clear all" that really ends apps, hold-to-uninstall, and a page for
  double tap and automatic sleep.
- **`q78-ready`** ("Fast apps"): chosen apps wait in memory without a window so a tap shows them at once. On this CPU an app's start
  is almost all its own work, so this was the only thing that helped: Files 3.5 s -> 1.2 s, Settings 6.1 s -> 1.2 s, Brave 5.5 s ->
  1.9 s, Telegram 6.5 s -> about 1.2 s. Costs memory (40-85 MB per GTK app, about 350 MB for Brave or Telegram), no CPU.
- **`q78-keys`**: power + volume chords (screenshot, split), double press for deep sleep, hold for the power menu,
  double tap on the dark screen to light it, and optional sleep by itself some time after the screen went off.
- **`q78-rotate`**: automatic rotation, or a small corner button that appears for 3 s when the tablet is turned.
- **On-screen keyboard**: a full PC layout for squeekboard (Esc, F1-F12, Ctrl/Super/Alt, arrows, Ins/Home/PgUp/PgDn/End/Del),
  English and Persian, generated by `keyboards/make.py`, coloured by `osk.css`.
- **`q78-clip`**: keeps copied text after the app that copied it is closed (`wl-clip-persist`).
- **`q78-usb`, `q78-cards`**: the tablet shows up on a computer as a network device and as an MTP device, SD cards included.
- **`q78-drive`**: the folder `Shared` is also a USB drive, so it appears by itself even in macOS Finder, which does not know MTP. The
  drive belongs to one side at a time: the computer has it from plugging in until eject, the tablet the rest of the time.
- **`50-q78-speaker.conf`**: the speaker's factory equaliser values rebuilt as a PipeWire filter chain, plus a limiter.
- **`q78-apps`**: packs the official ARM64 releases of a few apps into pacman packages and keeps them current.

## Three calibrations worth copying

- **Touch.** The chip's grid is a little larger than the glass. 30 taps on crosses gave the real edges; the fix is one udev line
  (`61-q78-touch.rules`, `LIBINPUT_CALIBRATION_MATRIX`). Mean error went from up to 16 px to under 6 px. Tools: `tools/test/cal.py`.
- **Speaker gain.** At the vendor's amplifier setting a full-scale signal clips. Eight tones from -18 to 0 dBFS, judged by ear,
  found the limit; the amplifier now runs 5 dB lower (`62-q78-sound.rules`).
- **Battery level over a restart.** The level is kept in a spare register of the clock chip, so the percentage no longer jumps
  after a restart. The percentage comes from the current that flowed; the voltage, which misleads by 20 % and more under 1 A, only
  corrects it, and never upwards while charging (`q78-battery.c`; `q78-battest` shows what the gauge did).
- **Clock after sleep.** The processor's counter stops in deep sleep; `arm,no-tick-in-suspend` makes Linux ask the clock chip.

## What is deliberately not here

| Not published | Why | What you do instead |
|---|---|---|
| Touch firmware (`q78-gsl1688.fw`) | vendor file | take it from your own device's Android |
| Wi-Fi/Bluetooth firmware and the radio calibration | vendor files; the calibration is per device | copy them from your own device |
| IMEI, `nvdata`/`nvram`/`proinfo` backups, Android images | private, per device | make your own backup first |
| Signing keys and SSH keys | private | `ssh-keygen`; the package and the cable login only trust your keys |
| Binaries, images, wallpapers, boot logo | built from the sources here, or not ours to share | build them |

## If you want to try this on your own device

The full route, step by step, is in **[docs/porting-guide.md](docs/porting-guide.md)**. In short:

1. **Back everything up first** with [mtkclient](https://github.com/bkerler/mtkclient), every partition, and keep it somewhere safe.
   The partitions `nvdata`, `nvram`, `protect1/2` and `proinfo` hold the IMEI and radio calibration: never write to them.
2. Find out what your boot loader tolerates. This one hangs with a current `fastboot`; `tools/mini_fastboot.py` talks to it slowly
   enough. Test kernels **from RAM** (`tools/ramboot.py`), never by writing them or through `reboot recovery`.
3. Start from the MT6735 mainline work (see credits), get a serial or USB console, then bring up one device at a time. The order
   that worked here: console, storage, display, touch, USB, PMIC, battery, GPU, Wi-Fi/Bluetooth, sound, sleep.
4. Keep the system on the computer (test mode) until it is complete. Only then write the kernel, start from it once, and only
   after that give Android's partitions to the new system.
5. Read `docs/how-it-works.md` before you lose the same days: the display that is black while screenshots look fine (a clock),
   the watchdog that restarts the tablet 20 s after start (an interrupt in the device tree), the USB cable that is dead after
   sleep, the test system that "restarts by itself" (it went to sleep on a disk that is a USB cable).

You can brick a device this way. Everything here was done on one tablet, by its owner, with a full backup.

## Credits

- The [MT6735 mainline](https://gitlab.com/mt6735-mainline) kernel work by **Yassine Oudjana**, with patches by Sonya Sireneva and
  Cristian Cozzolino, and the postmarketOS community around it. This port stands on that work.
- [zimage64](https://gitlab.com/sleirsgoevy/zimage64) and [mt6735-smp-fix](https://gitlab.com/mt6735-mainline/mt6735-smp-fix), which let
  a 32-bit boot loader start a 64-bit kernel on all four cores.
- [mtkclient](https://github.com/bkerler/mtkclient) for backup and rescue.
- [omamobile](https://github.com/omamobile/omamobile) (MIT), a touch shell for phones and tablets: the ideas for double tap to wake, sleep
  by itself, the Paste key, lz4 for compressed memory and the scheduler clamp. What was measured and what was left out is in
  [docs/how-it-works.md](docs/how-it-works.md).
- Arch Linux ARM, Phosh/phoc, squeekboard (its `number` and `pin` layouts are needed next to the ones here), PipeWire, Panfrost,
  uMTP-Responder.

## License

Everything under `kernel/` is derived from or written for the Linux kernel and is **GPL-2.0-only**. Everything else is under the
MIT license (see `LICENSE`).
