#!/usr/bin/env bash
# install.sh — Build + install the AUO A030VVN01 DPI panel driver (GPi Case 2 CM4)
# on Raspberry Pi OS Bookworm, via DKMS (auto-rebuilds on kernel updates).
set -euo pipefail

[ "$(id -u)" -eq 0 ] || { echo "Run as root:  sudo ./install.sh"; exit 1; }

PKG=panel-auo-a030vvn01
VER=1.0
SRC="/usr/src/${PKG}-${VER}"
KVER="$(uname -r)"
HERE="$(cd "$(dirname "$0")" && pwd)"

# Boot dir (Bookworm uses /boot/firmware)
if [ -d /boot/firmware ]; then BOOT=/boot/firmware; else BOOT=/boot; fi
CFG="$BOOT/config.txt"

echo "[*] Build dependencies..."
apt-get update
apt-get install -y build-essential dkms device-tree-compiler "linux-headers-${KVER}" 2>/dev/null \
  || apt-get install -y build-essential dkms device-tree-compiler raspberrypi-kernel-headers
[ -d "/lib/modules/${KVER}/build" ] || { echo "ERROR: missing kernel headers for ${KVER}"; exit 1; }

echo "[*] DKMS install of ${PKG}/${VER} ..."
rm -rf "$SRC"; mkdir -p "$SRC"
cp -a "$HERE/panel-auo-a030vvn01.c" "$HERE/Makefile" "$HERE/dkms.conf" "$SRC/"
dkms remove "${PKG}/${VER}" --all 2>/dev/null || true
dkms add    "${PKG}/${VER}"
dkms build  "${PKG}/${VER}"
dkms install "${PKG}/${VER}"

echo "[*] Autoload module at boot"
echo "${PKG}" > "/etc/modules-load.d/${PKG}.conf"

echo "[*] Compile + install device-tree overlay"
dtc -@ -I dts -O dtb -o "$HERE/vc4-kms-dpi-a030vvn01.dtbo" "$HERE/vc4-kms-dpi-a030vvn01-overlay.dts"
cp "$HERE/vc4-kms-dpi-a030vvn01.dtbo" "$BOOT/overlays/"

echo "[*] Update ${CFG} (timestamped backup first)"
cp -a "$CFG" "${CFG}.bak-$(date +%Y%m%d-%H%M%S)"
# The panel uses GPIO18/19 (PWM audio pins); free them.
sed -i 's/^dtparam=audio=on/dtparam=audio=off/' "$CFG"
if ! grep -q "dtoverlay=vc4-kms-dpi-a030vvn01" "$CFG"; then
cat >> "$CFG" <<'EOF'

# === AUO A030VVN01 panel — GPi Case 2 CM4 (keep your existing dtoverlay=vc4-kms-v3d) ===
gpio=0-17,19-25=a2
enable_dpi_lcd=1
display_default_lcd=1
dpi_group=2
dpi_mode=87
dpi_output_format=0x00016
hdmi_timings=640 0 41 40 41 480 0 18 9 18 0 0 0 60 0 24000000 1
dtoverlay=vc4-kms-dpi-a030vvn01
EOF
fi

echo
echo "[+] Done. Reboot to apply:   sudo reboot"
echo "    Verify after boot:        dmesg | grep -i a030vvn01"
echo "    If the panel stays dark, edit panel-auo-a030vvn01.c and flip"
echo "    SAMPLE_POSEDGE <-> SAMPLE_NEGEDGE, then re-run this script."
