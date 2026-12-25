# When the tablet does not start

Written for the owner of this tablet; `recover.sh` and the backup folders it names are on the owner's computer. Use it as a pattern for your own device.

Work through these in order. Nothing here touches your files in /home, except step 5.

## 1. Dark screen
Hold **Power for 15 seconds**, release, then hold it for 3 seconds. If the battery was empty, leave the tablet on the charger
for 30 minutes first: below 4 % it stays off and charges, and starts by itself once there is enough charge.

## 2. It starts, but something broke after an update
On the tablet, in Console:

    q78-rollback list      # restore points (the last 4 package changes)
    q78-rollback           # back to the newest one, system and kernel together

## 3. It does not start since a new kernel
Put a known good kernel back from the Mac.

1. Tablet off. Hold **Volume Up + Power** until a small menu appears.
2. Volume Up moves, Volume Down chooses: pick **Fastboot**. Connect the cable.
3. On the Mac, in this folder: `./recover.sh try` starts the last good kernel once, writing nothing.
   If the tablet comes up: `./recover.sh kernel` (same menu again) writes it for good.

Do not use the usual `fastboot` program for writing: this tablet's boot loader hangs with it. `recover.sh` uses its own.

## 4. No menu either
The chip has its own loader that nothing can erase. Tablet off, hold **both volume keys**, connect the cable; use mtkclient with the
saved partitions (`lk.bin`, `boot.bin`, `gpt.bin`) of the backup folder.

## 5. Back to Android (erases Arch and everything in it)
The last Android is kept as `boot`, `vendor`, `system` and `recovery` images with checksums in the backup folder
`android-final-2026-12-24`. In fastboot (step 3): `./recover.sh android`.

## IMEI
The numbers and the modem's own partitions are in the backup folder `fresh-2026-12-24`. The installation never writes to those
partitions. The folder is private: never publish it.
