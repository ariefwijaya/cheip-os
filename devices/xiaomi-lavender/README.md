# Xiaomi Redmi Note 7 (`xiaomi-lavender`)

Qualcomm Snapdragon 660 (SDM660), 4 GB RAM (also sold in 3/6 GB variants), Adreno 512 GPU, 6.3" 1080×2340 IPS LCD, eMMC + microSD, single `boot` partition (no A/B slots). 64-bit (`aarch64`).

Status: `port` (initial bring-up in progress, using upstream postmarketOS `device-xiaomi-lavender`, `firmware-xiaomi-lavender`, and `linux-postmarketos-qcom-sdm660`).

## Display Panel Variants

Redmi Note 7 units shipped with three display panel variants, each with its own device tree in `linux-postmarketos-qcom-sdm660`:

| Panel | DTB (`qcom/sdm660-xiaomi-lavender-*`) | Touchscreen |
|---|---|---|
| `tianma` | `sdm660-xiaomi-lavender-tianma` | Novatek NT36672A (`novatek-nvt-ts`) |
| `shenchao` | `sdm660-xiaomi-lavender-shenchao` | Novatek NT36672A (`novatek-nvt-ts`) |
| `boe` | `sdm660-xiaomi-lavender-boe` | FocalTech / TD4320 |

Make sure you flash the `boot.img` built for your phone's panel variant.

## Install

Cheip OS replaces Android: everything on the phone is erased. Back up first, and keep a copy of the stock MIUI fastboot ROM. Never write to `modem`, `persist`, or bootloader partitions.

1. Unlock the bootloader (Xiaomi Mi Unlock).
2. With the phone off, hold Volume Down + Power until `FASTBOOT` appears.
3. If coming from stock MIUI with dm-verity/AVB enabled (or if provided in the build), disable verification on `vbmeta`:
   ```sh
   fastboot --disable-verity --disable-verification flash vbmeta vbmeta.img
   ```
4. Flash the kernel boot image matching your panel and the root filesystem:
   ```sh
   fastboot flash boot boot.img
   fastboot flash userdata xiaomi-lavender.img
   fastboot reboot
   ```

Back to Android: boot into fastboot (`Volume Down + Power`) and flash the stock MIUI fastboot ROM.

## What's Here

- [`device.json`](device.json): device metadata, bring-up status, and notes.
- [`install.json`](install.json): fastboot installation steps for the installer.
- [`pkg/`](pkg): the `cheip-device-xiaomi-lavender` package:
  - `shell.env`: sets `FD_MESA_DEBUG=inorder` (for Adreno 5xx text rendering), `SLINT_SCALE_FACTOR=3`, and standard `linuxkms-*` DRM/KMS backend selection.
  - `cheip-shell.confd`: runs the shell as user `cheip`.
  - `91-cheip-lavender.rules`: grants the `video` group write access to backlight `bl_power`.
  - `cheip-device-xiaomi-lavender.post-install` / `.post-upgrade`: removes the Lumia-specific `cheip-firmware` service from the `default` runlevel.
