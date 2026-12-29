# How it works

These are the working notes of the port, kept as they were written. Paths are those of the working tree; in this repository
`mainline/k` is `kernel/`, `mainline/k/drv` is `kernel/drivers`, `mainline/k/dbg` is `kernel/debug`, `conn/port` is
`kernel/connectivity`, `kup` is `kernel/build`, `a64` is `system/`, and `ssh`, `ssh/tmp`, `boot`, `usb` are under `tools/`.
"The Mac" is the computer on the other end of the USB cable. Private folders named here (`private`, `conn/cal`, keys, backups)
are not published.

## Start-up
The boot loader (LK) starts `boot` (p7): kernel + device tree + small start program (`mainline/k/init`) in one image. The start program
shows the charging screen when needed, plays the Arch animation, then mounts the btrfs volume `q78arch` (p25+p23+p22+p24;
subvolumes `@ @home @snapshots @log`). If there is none it asks the Mac for a disk over USB (`a64/serve.sh`): the test mode.

## Folders
| Folder | Content |
|---|---|
| `mainline/k` | device tree, own drivers (`drv/`), start program, kernel options |
| `conn/port` | Wi-Fi/Bluetooth driver ported from the vendor's kernel |
| `kup` | automatic port: `q78-kernel-update [VERSION]` -> signed package in `kup/out` |
| `a64` | system image: `all.sh N` builds it, `files/` = configuration, `pkg/` = our packages, `install.sh` = installation |
| `ssh` | access to a *test* system; the installed one accepts only `cable` (update and check, nothing else) |
| `boot` | starting images from RAM; `good.img` is used by `recover.sh` |
| `private`, `conn/cal`, `kup/kernel.key` | Wi-Fi networks, this tablet's radio calibration, signing key: never publish |

## Our packages on the tablet
`linux-q78` (kernel), `q78-tablet` (keys, rotation, bar/home, sound curve, restore points, `q78-check`), and packages made from the
official builds: `brave-official`, `koreader-official`, `readest-official`, `v2rayn-official`. Telegram is the Flathub build.

## Things that cost time to find
- The display reads the picture through the **M4U clock**; switching it off gives a black panel while screenshots look fine.
  `ssh/tmp/flow.py` reads from the display chip whether a picture is really sent.
- The panel's red and blue are swapped; the light only changes with the next picture.
- Bluetooth switches the radio on as it registers, so it must choose the link to the chip itself (`mtk_wcn_wmt_set_btif_hif`).
- The boot loader hangs with current `fastboot`: use `mini_fastboot.py`. Never test kernels with `reboot recovery`.
- **Watchdog and the restart loop (fixed in 7.4.0.23).** With an interrupt in its device-tree node, `mtk_wdt` runs the watchdog in two
  stages: a warning after 5 s, a restart one stage later. On this board the warning never reaches the kernel; it stops all four cores at
  once. The kernel feeds the watchdog every 5 s as well, so both raced, and in the busiest moment, 20 s after the start, the warning
  sometimes won. `&toprgu { /delete-property/ interrupts; }` leaves one 10 s stage. To see it again on a test system with the old device
  tree: `ssh/tmp/bark2.py 7 3` (7 s survives, 3 s freezes). Do not put the interrupt back.
- To see what the cores did before a freeze: `mainline/k/dbg/q78-hb.c` (recorder in memory that survives the restart), read with
  `ssh/tmp/keep.py`. `boot/starts.sh N` restarts the installed system N times and reports every freeze.
- The Mac calls the cable network "inactive" for good if the tablet's side was not up when it asked. `q78-usb` therefore brings it up first
  and then plugs itself in anew. If there is still no network: `ssh/tmp/inst.sh` installs packages from the test system instead.
- **Cable after deep sleep (7.4.0.24 + q78-tablet 1.10).** Two causes. Sleep takes the USB block's power, so `mediatek.c` must set up the PHY
  and the interrupt switches again (`mtk_musb_wake`, added by `mainline/k/dbg/patch.py`). And `umtprd` ends when the cable goes, which
  unbinds the whole gadget: `q78-usb again` binds it anew. A silent cable does not mean the tablet is asleep: read the journal first.
- **Cards over MTP.** `/run/media/tablet` itself lies in memory; offering it as "SD card" would lose what is copied to its top level.
  `q78-cards` offers each mounted card instead. `usb/mtptest.py` (with the tools/mtk Python) writes, reads and deletes a test file.
- Sleep test: `ssh/tmp/plant.sh N` (test system) puts N self-ending sleeps on the installed system, `plant.sh off` shows the notes and removes it.
- **Charging sign.** The Mac's port gives about 800 mA; the tablet with full screen light takes about 1200 mA, so the battery can shrink on the
  cable. From 7.4.0.25 the state is "Charging" whenever the cable is in (above 10 %); `ssh/c status` and the home widget show the real current.
- `usb/mtp.py put Documents FILE...` copies files to the tablet and reads each one back.
- `nvdata`, `nvram`, `protect1/2`, `proinfo` hold the IMEI and calibration: never write to them.

## Installed on 2026-12-24
`install.sh boot SHA256` wrote the kernel first and the tablet was started from it; only then `install.sh erase-android` erased Android and
copied the system (21 minutes, every file under /usr compared by checksum). `./update-tablet.sh 7.4` was then run for real (4.5 minutes).
To install again: `a64/all.sh N`, move `a64/new.img` to `a64/root.img`, `a64/serve.sh`, start with `boot/start-test-system.sh`, run
`install.sh` on the tablet. An installed system starts from its own storage, so the disk of the Mac is only used when there is none.

Not tried yet: `recover.sh`, `q78-rollback`, charging a completely empty battery, a wall charger's speed, a real VPN server, MTP on a real Windows or Linux computer.

## Checks
`q78-check` on the tablet lists everything that should be there; `./update-tablet.sh check` runs it from the Mac.

## Fast apps (q78-ready)

Measured on this tablet, an app's start time is almost all its own work (loading libraries, building the first window) on a 988 MHz
A53; storage wait is under 10 % once files are cached, and the frequency governor makes no difference. So the gain is in not doing
that work at the moment of the tap.

- `a64/files/q78-ready` : `wait` kind runs the app as `app-q78ready-ID.service` with `--gapplication-service` (Brave:
  `--no-startup-window`). `/usr/lib/q78/ready.so` (source `q78-ready.c`, preloaded) holds the app so it does not leave after 10 s, and
  builds and drops one hidden GTK 4 window so style sheets, fonts and graphics are loaded. Only apps listed in
  `/usr/share/q78/ready.wait` are run this way: each was tried (`ssh/tmp/lt3.py`). Tried and left out: Calculator, Papers, Evince,
  Calendar, Mobile Settings, Iotas (no window from the waiting one), File Roller (shows a window while waiting).
  Telegram waits with `flatpak run --no-a11y-bus org.telegram.desktop -startintray`: no window, no processor time, about 350 MB, and
  a tap shows it in about 0.4 s over the bus (plain start: 6.5 s on a calm system; its audio and graphics set-up take most of that).
  Without `--no-a11y-bus` it runs in its slower screen-reader mode.
- `warm` kind: 25 s after an app is started the home page runs `q78-ready learn ID`, which keeps the list of program files the app
  has mapped (Flatpak paths turned into this system's) in `~/.cache/q78/warm/ID`; after login they are read at idle priority.
- Never started when less than size + 500 MB is available. Choice: `~/.config/q78/ready`, default `/usr/share/q78/ready.default`.
- The home page (`q78-navbar`) starts D-Bus-activatable apps over the bus, so a waiting one answers; closing still stops the unit,
  and `ExecStopPost` starts it waiting again. A unit still alive 3 s after stop is killed; a window that ignores close for 2.5 s
  (and has no dialog open) has its app ended.
- Measuring: `ssh/tmp/lt.py -- CMD` (plain start), `ssh/tmp/lt2.py BUS plain|warm CMD` (waiting). Do not run several at once on
  the test system: three in parallel made it restart.

## Battery level over a restart

`drv/q78-battery.c` keeps the level in the upper byte of the clock chip's alarm-hour register and starts from it, so the percentage
no longer jumps after a restart (was 77 → 89, now 92 → 92). Internal resistance used: 125 mΩ.

**Corrected in kernel package 7.4.0.30.** The level still jumped: on 27 December the tablet went off at 36 %, started on the charger at
56 %, reached "100 %" 64 minutes later with 845 mA still flowing in, and showed 84 % after the next start. The coulomb counter was right
all along; the voltage misled. After minutes at 1 A it is up to 0.1 V away from the resting voltage, which on the flat part of the curve
is 20 % and more. Now: the kept level is given up only for a difference the current cannot explain; while charging, the voltage can only
lower the level, not raise it; and 100 % is shown when the charging current has run out. `q78-battest` on the tablet (from the Mac
`ssh/c log battery | battest | batrest | batraw`) shows the gauge's line at every start, the history, a one-minute load test and a
four-minute rest.

**The clock stood still in sleep** (it was 36 hours late until the network corrected it): the processor's counter stops in deep sleep,
but Linux took it for one that goes on and so did not ask the clock chip. `arm,no-tick-in-suspend` in the board file cures it;
`ssh/c log batsleep` tests it with 60 s of sleep.

## Building the tablet package

`a64/pkg/make.sh VERSION [send]` builds and signs `q78-tablet`, and with `send` installs it over the cable.

## Touch calibration

The touch chip (silead gsl1688, raw grid 896 x 1664) reports a grid a little larger than the glass, and mainline has none of the vendor's correction. Measured on 2026-12-25 with 30 taps on crosses (`ssh/tmp/cal.py`, raw events with `ssh/tmp/evlog.py`): the glass spans raw x 15..871 and y 22..1661, so taps landed up to 16 px towards the middle/bottom. `files/61-q78-touch.rules` sets `LIBINPUT_CALIBRATION_MATRIX="1.0459 0 -0.0180 0 1.0150 -0.0136"`; a second 30 taps then had mean errors within 6 px. What is left is the chip's own scatter (about 5 to 15 px from tap to tap; the first sample of a touch can be 20 px off). libinput reads the matrix when the device appears, so a change needs a restart.

## The drive every computer shows (q78-tablet 1.46)

Finder does not know MTP, and a network share has to be opened by hand. Only a USB drive comes up by itself on every system, so `q78-usb` adds a third function to the cable, `mass_storage.0`, next to the network and MTP. It starts as an empty card slot.

- A file system can be mounted on one side only. `q78-drive` (`files/q78-drive.c`, static, 92 KB of memory) hands the image over: cable set up by a computer -> unmounted on the tablet, put into the slot; ejected, or the cable out for 3 s -> taken out, mounted as `~/Shared`, freed blocks given back with `fstrim`. A charger never sets the cable up, so the folder stays on the tablet.
- A file in `~/Shared` that is still open keeps the drive on the tablet until it is closed.
- While the computer has the drive the bare folder is `chattr +i`: nothing can be put where it would be hidden later.
- The image is `/home/.q78/drive.img`: 4 GB exFAT behind an MBR (partition at 1 MiB), sparse, without copy-on-write, outside the restore points. `q78-drive-new` lays it the first time from `/usr/share/q78/drive.img.zst` and never touches an existing one.
- No password: whoever has the tablet and a cable can read the drive (as with MTP).
- Trying it: the test system's cable (`mainline/k/usb.sh`) has the same empty slot; `Q78_STATE=/run/st` makes `q78-drive` read the cable's state from a file.
- Tried on macOS only. Windows and Linux get the same standard drive but have not been tried.

## On-screen keyboard

squeekboard reads layouts only from `~/.local/share/squeekboard/keyboards`, and colours only as GTK 3 user CSS, so `q78-tablet.install` copies `/usr/share/q78/keyboards/*` there and adds an `@import` of `/usr/share/q78/osk.css` to `~/.config/gtk-3.0/gtk.css`.
- `files/keyboards/make.py` writes `us.yaml` and `ir.yaml` (16 units wide, 6 rows). Each is installed as `NAME.yaml` and `NAME_wide.yaml`, plain and under `terminal/`: on this screen squeekboard always asks for the `_wide` name.
- A layout of ours named `us_wide` is found before squeekboard's own `number/us` and `pin/us`, so copies of those (`files/keyboards/number`, `pin`, from squeekboard 1.43.1) are installed under `number/` and `pin/` for every name.
- Size: dconf `sm/puri/Squeekboard` `scale-in-vertical-screen-orientation=1.4`, `scale-in-horizontal-screen-orientation=1.3`.
- CSS classes are the outline names (`sq_button.enter`, `.side`, `.fn` ...).
- The Back button of `q78-navbar` first asks `sm.puri.OSK0` whether the keyboard is visible and, if so, only hides it.

opencode comes from Arch `extra` as a dependency of `q78-tablet`.

## Speaker level

The speaker amplifier is fed from the MT6328 headphone stage. At the vendor's gain for it (step 9 = -1 dB, the driver's default) a full-scale signal overdrives the amplifier: with eight test tones from -18 to 0 dBFS (`ssh/tmp/steps.wav`, played with `aplay -D hw:0,0`, PipeWire stopped) the owner heard crackle from -4 dBFS up, and none at all with the gain 5 dB lower. `files/62-q78-sound.rules` therefore sets `Amplifier Gain Volume` to 4 (-6 dB) when the card appears; the limiter in `50-q78-speaker.conf` (ceiling -1 dBFS) stays as it was. The tablet has no capture device in this kernel, so this was judged by ear only.

### When the keyboard does not come (q78-tablet 1.35)
The keyboard button used to flip a state it had asked for, with errors ignored: when squeekboard hung, pressing did nothing until a
restart. Now the button never blocks the bar, looks after each request whether the keyboard is up, asks again up to three times, and then
kills and restarts `mobi.phosh.OSK.service`. If squeekboard does not answer at all it is restarted at once. Holding the button restarts it
by hand, for the case where it believes it is visible but is not. Tested on the test system in v2rayN's sudo window: normal presses,
squeekboard stopped (SIGSTOP), squeekboard killed, after locking, and after the screen was off. The original fault was never caught in
the act, so if it comes back, look for `keyboard:` lines with `ssh/c "log keyboard"`.

## The test system and sleep

Left alone on its lock screen the test system goes to sleep after about a minute. Its disk is the USB cable, so it never wakes and the tablet restarts into the installed system (this was the "restarts by itself about 65 s after start" of earlier notes). `ssh/tools` now masks `sleep.target` and `suspend.target` for the run; after that it stayed up 100 s untouched.

**32-bit playback is broken in `q78-audio`.** PipeWire picked S32_LE, and in that mode the output overflows above half of full scale (tones at -6 dBFS and louder came out wrecked, even with the lower amplifier gain; the same tones in S16_LE were clean, both straight to `hw:0,0` and through PipeWire at 100 %). This was the crackle "from the middle volume steps up" with music. `files/50-q78-format.conf` (a WirePlumber rule) fixes the speaker node to S16LE. S32_LE is no longer offered from kernel 7.4.0.27 on; the wrong bit in the 32-bit register values was not looked for.

X11 apps (v2rayN) never ask for the on-screen keyboard, so `q78-navbar` has a keyboard button that toggles `sm.puri.OSK0` `SetVisible`. `q78-tablet.install` now does `try-restart q78-navbar.service` for the user, so a new bar is in use without a restart of the tablet.

### Clipboard
On Wayland the copied text lives in the app that copied it; "Clear all" ends that app, and paste then gives nothing (seen as "Ctrl+V does not work" in v2rayN). `q78-clip.service` (user) runs `wl-clip-persist --clipboard regular`, which takes the text over at once. Checked: copy, end the copying program, paste into v2rayN's URL field with Ctrl, V on the on-screen keyboard. squeekboard's Ctrl/Alt/Super are switches: they stay on until tapped again.

### Black but lit screen after sleep (kernel 7.4.0.27)
Everything worked after waking (desktop, touch, light), only the picture was black. The picture engine reads memory through the display
bus arbiter (SMI larb0, `0x14016000`). Its register `0xfc0` says for each port whether addresses go through the M4U (the address
translation unit). The boot loader leaves it at 0, and we never set the M4U up. Deep sleep cuts the display's power, and the register
comes back as `0xff`: every read then goes through an M4U with an empty table, and the overlay engine shows black. All the usual signs
(vertical lines counted, "picture flows", DSI running) stay good, so it cannot be seen from those.
Found by comparing `ssh/c "log screen"` of the black state with the same numbers after a restart: only `LARB0 fc0` differed in a way that
mattered. `q78-panel.c` now puts it back on waking and says so in the log (`address unit switch is 0xff, was 0x0`); `q78-sleep post`
writes 0 too, for older kernels.

### Restart hangs with a frozen picture after a test sleep (kernel 7.4.0.28)
`sleeptest N` arms a guard: a watchdog that restarts the tablet if a sleep does not end. `q78-spm.c` did not put the watchdog back
afterwards: "restart the PMIC too" stayed on, and the watchdog itself stayed off. The next `reboot` hung at its very last step with
nothing left to end it, and only the reset button helped. The registers are now saved and restored. Ordinary sleeps never arm the guard.
`sleeptest Nu` sleeps without it, as the Power button does. One guarded and two unguarded test sleeps, followed by a restart, pass.

### Empty card slot filled the log (kernel 7.4.0.27)
`mtk-sd` wrote a warning for every unanswered command, and an empty slot is asked every second; this pushed the logs of failed sleeps
out of the 40 MB journal. A timeout with no card present is now silent.

### Sleep asked for again right after waking (q78-tablet 1.26)
Several quick presses of Power (sleep, wake, sleep) once left the tablet dead until a 15 s hold. `ssh/c "log prev"` (the log of the
start before this one) showed it: the second sleep's `rmmod wlan_gen2` ran while the wake-up work was still loading the driver, and the
kernel faulted in `wlanRemove`. Two guards: `q78-sleep pre` waits until `q78-wake.service` is over and 6 s have passed since it ended;
`q78-keys` ignores Power for 10 s (of awake time) after it asked for sleep, so extra presses neither light the screen nor ask again.
The fault itself is still in the vendor driver.

## Taken from omamobile (q78-tablet 1.38, kernel 7.4.0.29)
[omamobile](https://github.com/omamobile/omamobile) (MIT) is a touch shell on Hyprland for phones and tablets, with a profile for another MediaTek tablet with 3 GB. Its shell is not used here (this graphics chip runs phosh well, Hyprland is not a safe bet on it); ideas and settings were, each only after a measurement on this tablet.

| Idea | Measured here | Taken |
|---|---|---|
| zram with lz4 | writing 117 against 27 MB/s with zstd, a page back in 35 against 71 us; packs 3.8 to 1 instead of 5.7 | yes, `90-q78.conf` for zram-generator |
| real-time threads do not ask for top speed (`sched_util_clamp_min_rt_default = 0`) | speed changes while scrolling 44 -> 30-32 a second, time at top speed 7 -> 3-4 %; idle 17 -> 13-14 changes; apps start equally fast | yes, needs `CONFIG_UCLAMP_TASK` (kernel .29) |
| eMMC scheduler `none`, larger read-ahead | no difference | no |
| `NO_AT_BRIDGE=1` | no difference (Xournal++ 5.0 s both ways) | no |
| brightness by itself | there is no light sensor | no |
| double tap to wake | virtual touchscreen: a double tap lights the screen, one tap or two slow ones do not | yes, in `q78-keys` |
| sleep by itself | see below | yes, off until chosen |
| Paste over the keyboard, search on the home page | | yes, in `q78-navbar` |

The processor numbers are small: the lit screen itself uses far more than an idle processor.

**Double tap**: `q78-keys` opens the touchscreen only while the screen is off, so touches cost nothing extra otherwise. It works with the screen off, not in sleep: there the touch chip has no power, only Power wakes.

**Sleep by itself**: 5, 15, 30 or 60 minutes after the screen went off. Not while the cable is in, sound plays, more than 20 kB/s went over Wi-Fi in the last 30 s, or a program holds a sleep block (`systemd-inhibit`). `systemctl suspend --check-inhibitors` is no use for this: it also refuses because a user is logged in.

Both are set on the page **Tablet** (home page) and kept in `/var/lib/q78/keys`; the page tells `q78-keys` with one letter through `/run/q78-cmd`: `T`/`t` double tap on/off, `0`-`4` the time, `v` paste, `V` paste in a terminal, `q` sleep if nothing objects. `Q78_TEST=1 q78-keys` turns minutes into 3 s and ignores the cable; `Q78_TOUCH=name` takes another touchscreen.

**Home** also closes phosh's own overview, which used to stay open when the home page already was the active window (`OverviewActive` on `org.gnome.Shell` tells its state).

### An interrupted install left pacman locked (1.38)
A time limit on the Mac cut the cable session while pacman ran its last hooks; `/var/lib/pacman/db.lck` stayed and the next package was refused. `receive` now installs in a unit of its own (`q78-receive`), which finishes without the Mac; `installed` shows how it went. A leftover lock is removed at start (`r!` in `q78-memory.conf`). By hand, when no pacman runs: `sudo rm /var/lib/pacman/db.lck`.

## The home page (q78-tablet 1.43)
After dwm and dmenu, inside phosh, so that its top bar, lock screen and keyboard stay: one status line (processor, memory, storage, battery with the power going in or out), a search field, and all apps in one list, pinned ones first (hold an app to pin or remove it). Enter opens the marked result. The two pages with widgets of 1.41 are gone; notes written there stay in `~/.local/share/q78/notes.txt`. At rest bar and home take 3 ms of processor a second (19 before) and 95 MB.

**Every app fills the screen (1.47).** Tiling (1.43 to 1.46) and the older side by side are gone at the owner's wish: this screen is too small to share. phoc's `auto-maximize` is on and locked (`files/dconf.locks`), because phosh writes that key itself when it thinks a mouse and keyboard are attached; with it phoc ignores title drags, tile shortcuts and an app's own wish to be smaller. `q78-navbar` also enlarges whatever still reports itself smaller. Dialogs keep their size.

The home page used to shrink to a dot behind an app, since phoc draws covered windows too and apps ran a third slower. With `auto-maximize` it cannot shrink, so it is unmapped instead and comes back when the app closes; phosh's overview does not open in between.

**The screen stays lit (1.47).** `idle-delay=0` and `idle-dim=false`: it neither dims nor goes dark by itself, only the power key does that. `q78-navbar` resets both keys once in the user's own settings (`awake` in its conf); a later choice in Settings is kept.

**Row over the keyboard** (Paste, Emoji, Hide): a layer-shell window on the BOTTOM layer, so the keyboard gets its place first and the row lies on top of it. An emoji goes in by way of the clipboard, and the text copied before comes back.

**No blur behind the terminal.** 1.41 to 1.43 showed the wallpaper blurred there; 1.44 took it out again. GTK 4 gets no GL context on this graphics chip and draws with the processor, so while text runs a see-through terminal cost a third more (600 instead of 450 ms a second), and a picture inside the window up to 180 % more.

### dconf update ends the session (1.41)
`dconf update` tells every program that everything may have changed. phosh's dark-mode button then asks `org.gnome.settings-daemon.plugins.color` for a key it does not have, GLib aborts, and phosh takes all apps with it. Single changes (night light, dark mode) are harmless. The package runs `dconf update` only when phosh is not running; otherwise `greetd.service.d/q78-dconf.conf` does it at the next start.

### Opening the top bar without touching what is under it (1.42, 1.43)
phosh's bar is 32 px (4 mm) high, so a pull often begins below it, on the page. Four things follow from that:
- A finger drawn down on the home page belongs to the bar: nothing under it is pressed, and the bar opens (Super+M, letter `n` to `/run/q78-cmd`) when the finger leaves, so that it is not on the bar's page by then. Holding the Home button opens it in any app.
- The search field takes the keyboard when the finger leaves, and only if it did not move. It used to do so at the first contact, and a pull that began there brought search and keyboard up under the bar.
- The line above the buttons is phosh's handle for its own overview, a second search and a second list. An unseen overlay window (`q78-guard`) keeps fingers off it.
- While the bar's page is open no window is the active one; the guard is hidden then, and a swipe from the bottom edge puts the page away.

`ssh/tmp/drag.py` and `tap.py` imitate a finger; their pictures showed all of this only once a pull began on the search field.
