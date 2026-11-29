# Porting Ink OS

## How the pieces fit

```
shell (Home, Library, Reader, Stats, Settings)        core/src/shell.c
Folio components, immediate mode                       core/src/ui.c
canvas + baked fonts | EPUB -> reading text | paging   core/src/{gfx,font,epub,text}.c
----------------------------- ink/hal.h -----------------------------
ink_platform: display, input, clocks, battery, suspend, two directories
----------------------------------------------------------------------
ports/linux        ports/esp32        ports/sim
drivers/epd (SPI panel controllers over an ink_epd_bus)
```

A port fills in one `ink_platform` and calls `ink_shell_run`. The core uses
only C99, stdio and dirent, allocates two frame buffers at start, and about
40 KB more while converting an EPUB.

### Refresh

Each frame the shell redraws its canvas and compares it with the frame last
shown. Only the bounding box of the difference is flushed, with a partial
waveform; a full, flashing clean happens on the first frame, every N page
turns in a book (Settings), after eight large updates elsewhere, and on
request. A display without `INK_CAP_PARTIAL` gets full updates only.

### Scale and fonts

Sizes are in interface units (1/160 inch). The shell picks the largest font
pack whose scale does not exceed `dpi / 160`, so the available packs are the
available interface sizes: 75, 100, 150 and 200 percent. One-bit packs are for
two-tone panels; two-bit packs give smoothed text on grey panels. Link only
the packs a device needs (`INK_FONT_PACKS`), and regenerate them with
`python os/tools/bake_fonts.py` after changing type tokens.

### Input

Any subset works. The shell needs, at minimum, one key that produces
`INK_KEY_DOWN` and one way to produce `INK_KEY_SELECT` (a long press will do).
Focus moves through every control in drawing order when there is nothing in
the pressed direction, and every sub-screen has a Back control, so two inputs
reach everything. Touch ports feed raw contacts to `ink_touch_feed`, which
produces taps, holds and swipes the same way everywhere.

## A new Linux device

1. Get a kernel that drives the panel as a framebuffer (`/dev/fb0`) or exposes
   it on `spidev`. For i.MX EPDC devices the vendor kernel is usually needed.
2. Add `distro/buildroot/board/<name>/` with an `inkos.conf`, any kernel
   fragment, and a `configs/inkos_<name>_defconfig` that sets
   `BR2_PACKAGE_INKOS=y` and the overlay in `board/common/rootfs-overlay`.
3. Set what the device needs in `/etc/inkos.conf`:

| Key | Default | Meaning |
|---|---|---|
| `display` | `fbdev` | `fbdev`, or `epd` for an SPI panel |
| `fb` | `/dev/fb0` | Framebuffer device (8, 16, 24 or 32 bpp) |
| `rotate` | `0` | Interface rotation: 0, 90, 180, 270 |
| `dpi` | from the driver, else 160 | Panel density; sets the interface scale |
| `epd_panel` | | A name from `drivers/epd/ink_epd.c` |
| `spi`, `spi_hz` | `/dev/spidev0.0`, 4000000 | SPI device and clock |
| `gpiochip` | `/dev/gpiochip0` | GPIO character device for the pins below |
| `pin_dc`, `pin_rst`, `pin_busy`, `pin_power` | 25, 17, 24, -1 | Line offsets |
| `touch_rotate` | same as `rotate` | When the touch panel is mounted differently |
| `books`, `data` | `/books`, `/var/lib/inkos` | Where books and state live |
| `suspend` | `mem` | What to write to `/sys/power/state`; `none` to stay awake |
| `board` | `Linux device` | Name shown in Settings |

Keys can also be given on the command line: `inkos display=fbdev rotate=90`.
Keys and touch are read from every `/dev/input/event*` device.

On an i.MX EPDC framebuffer the port sends `MXCFB_SEND_UPDATE` after drawing,
trying the newer structure layout first and the older one second. On any other
framebuffer the drawing itself is the update.

## A new ESP32-S3 board

Copy a file in `ports/esp32/boards/`, set the pins, panel name, font pack and
flash size, and build with it in `SDKCONFIG_DEFAULTS`. Every option is listed
under "Ink OS board" in `idf.py menuconfig`. Storage is the SD card when one
mounts, otherwise the internal `storage` partition.

Other microcontrollers need a port of `ports/esp32/main/main.c`: an
`ink_epd_bus` (SPI write, three GPIOs, a delay), buttons, a millisecond clock,
and a FAT or littlefs mount reachable through stdio. Budget about 100 KB of
RAM for an 800 x 480 panel and 300 KB of flash plus the font pack.

## A new panel

Add a line to `ink_epd_panels` if the controller is one already supported.
Native width runs along the controller's source lines; use `rotate` to turn
the interface. For a new controller, implement wake, a windowed flush and
sleep beside the existing ones in `drivers/epd/ink_epd.c`, and extend the
emulated controller in `tests/tests.c` so its RAM addressing is checked.
The update-control bytes and timing follow vendor reference code and need
checking on the physical panel.
