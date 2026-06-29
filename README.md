# GPi Case 2 (CM4) DPI panel driver for Raspberry Pi OS — AUO A030VVN01

A standalone, out-of-tree **DRM panel kernel module + device-tree overlay** that lights up
the 3.0" 640×480 DPI display of the **Retroflag GPi Case 2** (Compute Module 4 version)
on **Raspberry Pi OS Bookworm (64-bit, KMS)**.

The panel is an **AUO A030VVN01**. On modern Raspberry Pi OS the display stack is full-KMS,
and the generic `vc4-kms-dpi-generic` overlay does **not** set the bus flags this panel needs,
so the screen stays **completely dark** even though the kernel reports the DPI connector as
`connected / enabled / 640x480`. Recalbox makes it work by *patching the in-kernel
`panel-simple` driver*; since `panel-simple` is built-in (`=y`) on Raspberry Pi OS and cannot
be replaced, this project ships the same panel as a **dedicated standalone module** that
registers the `auo,a030vvn01` compatible — so it coexists cleanly with the built-in driver.

> Result: the GPi Case 2 (CM4) screen comes up automatically at boot, showing the console at
> 640×480, on stock Raspberry Pi OS — while keeping `apt`/Docker/everything else intact.

## Hardware / software

| | |
|---|---|
| Case | Retroflag GPi Case 2 (CM4 cartridge) |
| Panel | AUO A030VVN01 — 640×480, 18-bit RGB666 (CPADHI), DPI |
| Board | Raspberry Pi Compute Module 4 |
| OS | Raspberry Pi OS **Bookworm** 64-bit (Lite or Desktop), full KMS |
| Tested kernel | `6.12.93+rpt-rpi-v8` |

## How it works

* `panel-auo-a030vvn01.c` — a small DRM panel `platform_driver` that publishes the fixed
  640×480@60 mode and, crucially, sets in `get_modes()`:
  * `bus_format = MEDIA_BUS_FMT_RGB666_1X24_CPADHI`
  * `bus_flags  = DRM_BUS_FLAG_PIXDATA_SAMPLE_POSEDGE`  ← the bit the generic overlay never set
  * `bpc = 6`, size 60×45 mm, connector type `DPI`
* `vc4-kms-dpi-a030vvn01-overlay.dts` — wires the panel node (`compatible = "auo,a030vvn01"`)
  to the Pi's `&dpi` encoder with the 18-bit CPADHI pinctrl and `dpi_out <-> panel_in` endpoints.

### ⚠️ Pixel-clock edge note
This unit lights up with **`SAMPLE_POSEDGE`** (the *opposite* of Recalbox's `SAMPLE_NEGEDGE`).
If **your** panel stays dark or shows phase artefacts, flip the flag in
`panel-auo-a030vvn01.c` to `DRM_BUS_FLAG_PIXDATA_SAMPLE_NEGEDGE` and rebuild.

## Requirements

```bash
sudo apt update
sudo apt install -y build-essential dkms device-tree-compiler raspberrypi-kernel-headers
# (raspberrypi-kernel-headers pulls the headers matching your running kernel)
```

## Install (recommended: DKMS — survives kernel updates)

```bash
git clone https://github.com/<your-user>/gpicase2-cm4-panel.git
cd gpicase2-cm4-panel
sudo ./install.sh
sudo reboot
```

`install.sh` builds the module via **DKMS** (so it auto-rebuilds when the kernel is upgraded),
compiles and installs the overlay, and adds the required lines to `config.txt`
(a timestamped backup is made first).

## Manual install

```bash
make                                   # builds panel-auo-a030vvn01.ko
sudo make install                      # installs to /lib/modules/$(uname -r)/extra + depmod
dtc -@ -I dts -O dtb -o vc4-kms-dpi-a030vvn01.dtbo vc4-kms-dpi-a030vvn01-overlay.dts
sudo cp vc4-kms-dpi-a030vvn01.dtbo /boot/firmware/overlays/
echo 'panel-auo-a030vvn01' | sudo tee /etc/modules-load.d/panel-auo-a030vvn01.conf
```

Then add to `/boot/firmware/config.txt` (keep your existing `dtoverlay=vc4-kms-v3d`).
This is the exact block verified working on the GPi Case 2 CM4:

```ini
dtparam=audio=off                       # the panel uses GPIO18/19 (frees PWM audio)
gpio=0-17,19-25=a2                      # DPI pins to ALT2
enable_dpi_lcd=1
display_default_lcd=1
dpi_group=2
dpi_mode=87
dpi_output_format=0x00016
hdmi_timings=640 0 41 40 41 480 0 18 9 18 0 0 0 60 0 24000000 1
dtoverlay=vc4-kms-dpi-a030vvn01
```

> The kernel module supplies the mode/format/bus-flags; the `enable_dpi_lcd`/`dpi_*`/
> `hdmi_timings` lines are kept because they match the verified-working firmware setup.

(Optional, makes the DPI the primary console) add to `/boot/firmware/cmdline.txt`:
`video=HDMI-A-2:d`

`sudo reboot`.

## Verify

```bash
lsmod | grep a030vvn01
sudo dmesg | grep -i a030vvn01     # "AUO A030VVN01 DPI panel registered (640x480, RGB666_CPADHI)"
cat /sys/class/drm/card*-DPI-1/status   # connected
```

The screen should show the console at 640×480 after boot. There is **no software backlight**
(`/sys/class/backlight` is empty) — the backlight is hardware-driven and turns on with a valid
DPI signal; this is expected.

## Uninstall

```bash
sudo dkms remove panel-auo-a030vvn01/1.0 --all
sudo rm -f /boot/firmware/overlays/vc4-kms-dpi-a030vvn01.dtbo /etc/modules-load.d/panel-auo-a030vvn01.conf
# then remove the added lines from config.txt and reboot
```

## Credits

* Panel parameters (timings, `RGB666_1X24_CPADHI`, sync polarity) reverse-engineered from the
  **Recalbox** kernel patch that adds `auo,a030vvn01` to `panel-simple.c`.
* Raspberry Pi `rpi-6.12.y` DRM panel API.

## License

GPL-2.0 — see [LICENSE](LICENSE). (Kernel modules must be GPL-compatible.)
