#!/bin/sh
set -e
here=$(dirname "$0")
install -m 0644 "$here/inkos.conf" "$TARGET_DIR/etc/inkos.conf"
mkdir -p "$TARGET_DIR/books"
# Turn the SPI bus on in the firmware configuration.
config="$BINARIES_DIR/rpi-firmware/config.txt"
if [ -f "$config" ] && ! grep -q '^dtparam=spi=on' "$config"; then
    printf '\n# Ink OS: e-paper HAT\ndtparam=spi=on\n' >> "$config"
fi
