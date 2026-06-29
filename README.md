<div align="center">

# 🎮 GPi Case 2 (CM4) Display Driver for Raspberry Pi OS

**A DRM panel kernel module + device-tree overlay that lights up the
Retroflag GPi Case 2 (Compute Module 4) screen on modern Raspberry Pi OS.**

![License](https://img.shields.io/badge/license-GPL--2.0-blue.svg)
![Platform](https://img.shields.io/badge/Raspberry%20Pi%20OS-Bookworm%2064--bit-c51a4a?logo=raspberrypi&logoColor=white)
![Board](https://img.shields.io/badge/board-CM4-success)
![Kernel](https://img.shields.io/badge/kernel-6.12.y-orange)
![Panel](https://img.shields.io/badge/panel-AUO%20A030VVN01-lightgrey)

</div>

---

> **TL;DR** — On Raspberry Pi OS Bookworm (full KMS), the GPi Case 2 CM4 screen stays
> **completely dark**: the generic `vc4-kms-dpi-generic` overlay doesn't set the bus flags
> this panel needs, even though the kernel reports the DPI connector as
> `connected / enabled / 640x480`. This project ships the panel as a small **standalone
> DRM driver** (+ overlay, + DKMS) so the display comes up automatically at boot — on
> **stock Raspberry Pi OS**, keeping `apt`, Docker and everything else intact.

The panel is an **AUO A030VVN01** (640×480, 18-bit RGB666). Recalbox lights it by *patching the
in-kernel `panel-simple` driver* — but `panel-simple` is built-in (`=y`) on Raspberry Pi OS and
can't be replaced. So this driver registers the panel under its own `auo,a030vvn01` compatible
and coexists cleanly with the built-in one.

## 📑 Table of contents
- [Hardware & requirements](#-hardware--requirements)
- [Quick install](#-quick-install-dkms--recommended)
- [Step-by-step](#-step-by-step)
- [Manual install (no DKMS)](#-manual-install-no-dkms)
- [config.txt reference](#-configtxt-reference)
- [Verify](#-verify)
- [Troubleshooting](#-troubleshooting)
- [How it works](#-how-it-works)
- [Uninstall](#-uninstall)
- [Credits](#-credits)

## 🧰 Hardware & requirements

| | |
|---|---|
| **Case** | Retroflag GPi Case 2 (CM4 cartridge) |
| **Board** | Raspberry Pi Compute Module 4 |
| **Panel** | AUO A030VVN01 — 640×480, 18-bit RGB666 (CPADHI), DPI |
| **OS** | Raspberry Pi OS **Bookworm** 64-bit (Lite or Desktop), full KMS |
| **Tested kernel** | `6.12.93+rpt-rpi-v8` (any `rpi-6.12.y` should work) |

```bash
sudo apt update
sudo apt install -y build-essential dkms device-tree-compiler raspberrypi-kernel-headers
```

## 🚀 Quick install (DKMS — recommended)

DKMS rebuilds the module automatically whenever the kernel is upgraded, so the screen keeps
working after `apt upgrade`.

```bash
git clone https://github.com/pablohectorgonzalez/gpicase2-cm4-panel.git
cd gpicase2-cm4-panel
sudo ./install.sh
sudo reboot
```

That's it — after the reboot the console appears on the GPi screen at 640×480. ✨

## 🪜 Step-by-step

If you prefer to understand each step, `install.sh` does the following:

1. **Install build tools & headers**
   ```bash
   sudo apt install -y build-essential dkms device-tree-compiler raspberrypi-kernel-headers
   ```
2. **Register the module with DKMS** (source copied to `/usr/src/panel-auo-a030vvn01-1.0/`)
   ```bash
   sudo dkms add .
   sudo dkms build panel-auo-a030vvn01/1.0
   sudo dkms install panel-auo-a030vvn01/1.0
   ```
3. **Load it at boot**
   ```bash
   echo 'panel-auo-a030vvn01' | sudo tee /etc/modules-load.d/panel-auo-a030vvn01.conf
   ```
4. **Build & install the device-tree overlay**
   ```bash
   dtc -@ -I dts -O dtb -o vc4-kms-dpi-a030vvn01.dtbo vc4-kms-dpi-a030vvn01-overlay.dts
   sudo cp vc4-kms-dpi-a030vvn01.dtbo /boot/firmware/overlays/
   ```
5. **Edit `config.txt`** — see the [reference block](#-configtxt-reference) below.
6. **Reboot.**

## 🔧 Manual install (no DKMS)

If you don't want DKMS (note: you'll have to rebuild after every kernel update):

```bash
make                                    # builds panel-auo-a030vvn01.ko
sudo make install                       # -> /lib/modules/$(uname -r)/extra + depmod
echo 'panel-auo-a030vvn01' | sudo tee /etc/modules-load.d/panel-auo-a030vvn01.conf
dtc -@ -I dts -O dtb -o vc4-kms-dpi-a030vvn01.dtbo vc4-kms-dpi-a030vvn01-overlay.dts
sudo cp vc4-kms-dpi-a030vvn01.dtbo /boot/firmware/overlays/
# then edit config.txt and reboot
```

## ⚙️ config.txt reference

Add to **`/boot/firmware/config.txt`** (keep your existing `dtoverlay=vc4-kms-v3d`). This is the
exact block verified working on the GPi Case 2 CM4:

```ini
# --- AUO A030VVN01 panel (GPi Case 2 CM4) ---
dtparam=audio=off                       # panel uses GPIO18/19 (frees the PWM-audio pins)
gpio=0-17,19-25=a2                       # route the DPI pins to ALT2
enable_dpi_lcd=1
display_default_lcd=1
dpi_group=2
dpi_mode=87
dpi_output_format=0x00016
hdmi_timings=640 0 41 40 41 480 0 18 9 18 0 0 0 60 0 24000000 1
dtoverlay=vc4-kms-dpi-a030vvn01
```

Optional — make the DPI the primary console by adding to **`/boot/firmware/cmdline.txt`**:
```
video=HDMI-A-2:d
```

> The DRM module supplies the mode, color format and bus flags. The `enable_dpi_lcd` / `dpi_*` /
> `hdmi_timings` lines are kept because they mirror the verified-working firmware setup.

## ✅ Verify

```bash
lsmod | grep a030vvn01
sudo dmesg | grep -i a030vvn01
#  -> AUO A030VVN01 DPI panel registered (640x480, RGB666_CPADHI)
cat /sys/class/drm/card*-DPI-1/status     # connected
```

The console should show on the GPi screen at 640×480. There is **no software backlight**
(`/sys/class/backlight` is empty) — the backlight is hardware-driven and turns on with a valid
DPI signal. This is expected.

## 🛟 Troubleshooting

| Symptom | Fix |
|---|---|
| **Screen stays dark** but `dmesg` shows the panel registered | Flip the pixel-clock edge: in `panel-auo-a030vvn01.c` change `DRM_BUS_FLAG_PIXDATA_SAMPLE_POSEDGE` ⇄ `..._NEGEDGE`, then re-run `sudo ./install.sh` and reboot. Panels/units vary. |
| **Wrong / inverted colors** | Swap the bus format in `get_modes()` to `MEDIA_BUS_FMT_BGR666_1X24_CPADHI`. |
| **Screen black after a kernel update** | If you used the manual install, rebuild: `make && sudo make install`. DKMS installs do this automatically. |
| **Image shifted / unstable** | Fine-tune the porches in the `a030vvn01_mode` struct (within the panel's range). |

> 💡 On the very first boot after install the panel may need one press of the case's
> power/sleep button to wake the backlight; subsequent clean boots come up on their own.

## 🧠 How it works

* **`panel-auo-a030vvn01.c`** — a DRM `platform_driver` that publishes the fixed 640×480@60 mode
  and, in `get_modes()`, sets on `connector->display_info`:
  * `bus_format = MEDIA_BUS_FMT_RGB666_1X24_CPADHI`
  * `bus_flags  = DRM_BUS_FLAG_PIXDATA_SAMPLE_POSEDGE`  ← the bit the generic overlay never set
  * `bpc = 6`, physical size 60×45 mm, connector type `DPI`
* **`vc4-kms-dpi-a030vvn01-overlay.dts`** — wires the panel node (`compatible = "auo,a030vvn01"`)
  to the SoC `&dpi` encoder using the 18-bit CPADHI pinctrl and `dpi_out ↔ panel_in` endpoints.

Because the overlay's panel `compatible` is **only** `auo,a030vvn01` (no `simple-panel` fallback),
the built-in `panel-simple` never claims it — only this module does.

## 🧹 Uninstall

```bash
sudo dkms remove panel-auo-a030vvn01/1.0 --all
sudo rm -f /boot/firmware/overlays/vc4-kms-dpi-a030vvn01.dtbo
sudo rm -f /etc/modules-load.d/panel-auo-a030vvn01.conf
# remove the added block from /boot/firmware/config.txt, then reboot
```

## 🙏 Credits

* Panel parameters (timings, `RGB666_1X24_CPADHI`, sync polarity) reverse-engineered from the
  **[Recalbox](https://gitlab.com/recalbox/recalbox)** kernel patch that adds `auo,a030vvn01`
  to `panel-simple.c`.
* Built on the Raspberry Pi `rpi-6.12.y` DRM panel API.

## 📄 License

[GPL-2.0](LICENSE) — kernel modules must be GPL-compatible.

---

<div align="center">
<sub>Made for the Retroflag GPi Case 2 + CM4 community. PRs and panel-edge reports welcome.</sub>
</div>
