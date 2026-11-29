# Ink OS

Ink Home's shell as a system of its own: Home, Library, a built-in EPUB and
TXT reader, reading statistics and Settings, drawn straight to an e-ink panel
with no Android underneath.

![Home, the reader, Library, reading statistics and Settings on a 480 x 800 panel](docs/shots/simulator-480x800.png)

*The simulator at 480 x 800, the shape of a 3.97-inch panel held upright.*

One portable C core runs on two kinds of hardware:

| Hardware | Kernel | What you install |
|---|---|---|
| Boards with an MMU: Raspberry Pi, i.MX e-readers (Kobo, reMarkable 1 class), anything with a Linux framebuffer or an SPI panel | Linux | A Buildroot image in which the shell is the whole interface (`distro/buildroot`) |
| Microcontrollers: ESP32-S3 e-paper boards | FreeRTOS (ESP-IDF) | A firmware image (`ports/esp32`) |

An ESP32-S3 cannot run Linux in any useful way (it has no MMU and a few
megabytes of RAM), so "Ink OS on a microcontroller" is the same shell and
drivers on FreeRTOS rather than a Linux build. Everything above the hardware
layer, including the panel drivers, is shared.

## Status

| Part | State |
|---|---|
| Core (drawing, fonts, EPUB, pagination, shell) | Tested on the host: `ctest` runs it end to end on virtual panels from 200 x 200 to 1404 x 1872 |
| Simulator | Works; scripted screenshots, and an interactive window when SDL2 is installed |
| Linux image, QEMU x86_64 | Built and booted; see "Try the image in QEMU" |
| Linux framebuffer + i.MX EPDC refresh | Framebuffer path exercised in QEMU. The EPDC ioctl path has not run on a real e-reader |
| SPI panel drivers (SSD168x, SSD1677, UC8179) | RAM windows, rotation and polarity tested against an emulated controller. Not yet run on a physical panel |
| ESP32-S3 firmware | Written against ESP-IDF 5.4; **not yet compiled or flashed** |
| Raspberry Pi image | Configuration written; not yet built or booted |

Not in this version: Wi-Fi, cover images, PDF, the Home widget editor, and
third-party apps. The Android launcher in `app/` remains the way to run Ink
Home on Android e-readers such as Boox devices, whose bootloaders and panel
drivers are tied to their Android kernels.

## Try it on your computer

```sh
cmake -S os -B build && cmake --build build
ctest --test-dir build --output-on-failure

mkdir -p books && cp os/tests/fixtures/* books/
build/inkos-sim --size 480x800 --dpi 235 --books books --data state \
    --script "shot home.png; key down; key down; key select; shot next.png"
```

With SDL2 development files installed, `build/inkos-sim` without `--script`
opens a window: arrows move, Enter selects, Esc goes back, PageUp and PageDown
turn pages, the mouse is the touchscreen.

## Try the image in QEMU

```sh
cd buildroot   # a Buildroot 2025.02 tree
make BR2_EXTERNAL=/path/to/ink-home/os/distro/buildroot inkos_qemu_x86_64_defconfig
make
qemu-system-x86_64 -M pc -m 256 -kernel output/images/bzImage \
    -drive file=output/images/rootfs.ext2,if=virtio,format=raw \
    -append "rootwait root=/dev/vda console=ttyS0 quiet" -serial stdio \
    -device VGA,edid=on,xres=768,yres=1024
```

![Home, a page of a book, and Home again with progress, captured from the booted image](docs/shots/qemu-768x1024.png)

*Captured from the image running in QEMU, driven by its keyboard.*

The shell starts from `/etc/inittab` and is restarted by init if it exits.
Books live in `/books`, state in `/var/lib/inkos`, device settings in
`/etc/inkos.conf`.

## Flash an ESP32-S3 board

```sh
cd os/ports/esp32
cp ~/my-books/*.epub books/          # packed into internal storage
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/waveshare-s3-epaper-3in97.defaults" \
    set-target esp32s3 build flash monitor
```

Board files exist for the Waveshare ESP32-S3-ePaper-3.97 and -1.54. Pins come
from Waveshare's published code; the 3.97's controller is assumed to be
SSD1677-compatible. With one button, press to move and hold to select; in a
book, press for the next page and hold for the menu.

## Layout

```
core/            portable C99: gfx, fonts, EPUB, pagination, UI components, shell
core/fonts/      baked font packs (tools/bake_fonts.py)
drivers/epd/     SPI e-paper controllers, shared by every port
ports/sim/       desktop simulator
ports/linux/     framebuffer / EPDC, spidev panels, evdev input
ports/esp32/     ESP-IDF project and board files
distro/buildroot Buildroot external tree: package, init, board configurations
tests/           host tests and fixtures
docs/porting.md  bringing up a new board or panel
```

Design tokens are shared with the Android app: `python tools/tokens.py`
regenerates both `Tokens.java` and `core/include/ink/tokens.h` from
`design/tokens.json`.
