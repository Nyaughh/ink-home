# Ink Home

A calm, reading-first home screen for e-ink Android tablets.

**[Website](https://inkhome.lh3k.dev)** Â· **[Download](https://github.com/Nyaughh/ink-home/releases/latest/download/ink-home.apk)** for Android 11 and newer

![Ink Home showing the current book, its progress and favorite apps](docs/shots/phase4-home-c69.png)

*Home on the Boox C69, captured during Phase 4 of the 2.0 redesign. The download above opens the latest published release.*

- **Your current book**: cover, title, progress and the app it opens in, read
  straight from NeoReader's library or tracked for any other reader.
- **Library**: covers pulled from EPUB, PDF and CBZ files; Reading, All,
  Finished and Collections; search, sort and type filters.
- **Reading time**: minutes per day and per book, streaks, a weekly chart and a
  monthly calendar. An optional daily goal.
- **Built-in reader**: EPUB and TXT laid out natively (no WebView), with page
  turns by tap, swipe or page keys, contents, font, size, spacing, margins and
  justification, a full refresh every few pages, and your place kept across
  text changes. Or open books in NeoReader, KOReader or another app; their
  time still counts, and KOReader's progress shows too.
- **Home** opens with your current book, Up next and favourite apps. Choose
  the **Edit Home layout** tile in the pull-down panel, open **Settings › Home**,
  or hold a widget and choose **Edit layout**. Drag a widget to move it. Select
  it and drag any corner to resize from that edge. Tap the info button beside
  the widget name for width and height steppers, move arrows, styles and widget settings.
  Save applies your draft.
- **Add** opens a picker grouped by widget, including a square reading-goal
  ring. The picker follows your pages or scrolling preference.
  **Settings › Home grid** controls grid dimensions and the default widget
  border. Individual widgets can override that border.
- Add widgets from installed apps in **Settings › Home**. Android asks you to
  approve binding when needed. The redraw limit defaults to once a minute.
- The dock keeps Settings at the left, today's reading in the middle and the
  navigation menu under the chevron. Tap the status strip for device controls.
- Swipe sideways, press a page key or use the arrow buttons to move through
  paged lists. In Settings, text size and interface size can be adjusted separately.
- In **Settings › Controls**, select an action and press a hardware key to bind
  it. You can assign several inputs to one action or swap conflicting bindings.
  The launcher and paged lists use the same key and swipe assignments for supported
  actions. In the built-in reader,
  choose the original tap layout, three columns, three rows, or five zones
  with a separate top and bottom. Assign a tap or swipe to open contents,
  skip a chapter or clean the screen. Reset to defaults restores the original
  bindings and tap layout while keeping your page-key direction preference.
- **Made for e-ink**: paged lists and hardware page keys, monochrome or colour covers, and adjustable refresh on compatible Onyx firmware. LCD and OLED devices default to scrolling and can follow the system theme.
- **Status bar and quick panel**: clock, Wi-Fi, battery and notifications,
  with controls selected for the device. Tap the strip or swipe down on it.
  Volume follows connected media outputs. On Boox firmware that reports a
  speaker even when none is fitted, Ink Home requires a separate speaker
  capability or a connected output such as headphones. This can hide the
  built-in volume control on some speaker-equipped Boox devices.
- **Sleep screen and wallpaper**: generate a panel-sized picture from your current book or an image. On Boox, Ink Home sets it as the sleep screen itself and updates it as you read. On other devices, choose it in your screensaver settings. Home can also show a faded wallpaper.
- **Updates**: checks this repository's releases and installs new versions
  after asking.

Ink Home is plain Java on the Android framework, with no libraries. It has no
accounts, tracking or ads, and only goes online to check for its own updates.

## Ink OS

`os/` holds Ink OS: the same reading-first shell as a system of its own, with
no Android underneath. A portable C core (Home, Library, an EPUB and TXT
reader, reading statistics, Settings) runs on Linux boards as a Buildroot image
and on ESP32-S3 e-paper boards as firmware. It is at an early stage; see
[os/README.md](os/README.md) for what has been tested and how to try it in the
simulator or QEMU.

## Screen refresh and Refresh edge

On compatible Boox devices, **Clean screen** requests a flashing full refresh (GC 98). The dock menu, control panel, Home key while already on Home, and **Settings › Display & refresh › Strong clean now** use the same action. Automatic cleans at the configured page interval also request GC 98. When the native request is unavailable on e-ink, a manual clean flashes Ink Home’s window black and white.

**Refresh edge** is a slim tab that starts tucked halfway down the side of the screen. Enable display-over-other-apps access to use it over other apps. Tap for a full clean or hold for the menu. Drag along the edge to change its height or across the screen to switch sides. On release it tucks against the nearest side and remembers its height and side for each rotation. If the native request is unavailable, it briefly flashes a full-screen overlay.

The optional Ink Shell accessibility service adds a floating clock with panel shortcuts. It receives window-change events and uses the foreground app’s package name for per-app Refresh edge settings. Its Android service declaration disables access to window contents. The launcher works with Shell turned off.

## Install

On the tablet, download `ink-home.apk` from the
[latest release](https://github.com/Nyaughh/ink-home/releases/latest), open it,
then press Home and choose Ink Home > Always.

Or from a computer with `adb`:

```sh
adb install ink-home.apk
adb shell appops set dev.inkhome MANAGE_EXTERNAL_STORAGE allow   # find your books
adb shell appops set dev.inkhome GET_USAGE_STATS allow           # reading time
adb shell cmd notification allow_listener dev.inkhome/dev.inkhome.Notifs
adb shell cmd package set-home-activity dev.inkhome/.MainActivity
```

## Updates

About twice a day on Wi-Fi, Ink Home reads the latest release here. If it's
newer, it asks, downloads `ink-home.apk`, checks it against
`ink-home.apk.sha256` when that asset is present, and passes it to Android's installer. Android only
accepts an update signed with the same key as the installed app. The check can
be turned off in Settings > Updates.

## Development and release builds

You need JDK 17 and the Android SDK.

```sh
./gradlew assembleRelease
```

For development, run `./gradlew assembleDebug test`. The debug APK installs as
**Ink Home dev** (`dev.inkhome.dev`) alongside the release. It has its own
preferences, file-provider authority and permissions. Open its launcher icon
to try it while keeping your existing default Home app.

Release builds are signed with the key named in the file `INKHOME_SIGNING`
points to (or `../keys/keystore.properties`): `storeFile`, `storePassword`,
`keyAlias` and `keyPassword`. Without it they're signed with your debug key,
which can't update an official install.

For a release, bump `versionCode` and `versionName` in
`app/build.gradle`, build, then attach `ink-home.apk` and its `.sha256` to a
GitHub release tagged `v<versionName>`.
