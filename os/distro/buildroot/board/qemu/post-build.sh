#!/bin/sh
# Device configuration and a couple of public-domain books to read.
set -e
here=$(dirname "$0")
install -m 0644 "$here/inkos.conf" "$TARGET_DIR/etc/inkos.conf"
mkdir -p "$TARGET_DIR/books"
cp "$here"/../../../../tests/fixtures/* "$TARGET_DIR/books/"
