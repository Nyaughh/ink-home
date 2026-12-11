# Changelog

## 2.7.1 (2026-12-11)

- Uses much less battery while you read in another app with the Book sleep screen on. The sleep picture is redrawn only when your page, chapter or book changes, and reading time is re-read every few minutes instead of every minute.
- The sleep picture is never rewritten while the screen is off.
- Home's clock, calendar and battery widgets, the notification count and the app list no longer update while Home is hidden or the screen is off; they catch up when Home is shown again.
- Today's reading time on the sleep screen can now be a few minutes behind.

## 2.7.0 (2026-12-02)

- Presets: Save this layout as a preset keeps it in the Presets list, with its look. Remove a saved preset deletes one. Export to a file is still there for sharing.
- The Reading preset is borderless with no gaps, keeps the app bar at the bottom, and leaves the clock out of the top bar. Bento puts the apps in the top bar's ☰ menu and shows the time.
- The Favourites heading shows above a full-width row of apps again.
- Tap the Up next heading to open the library.

## 2.6.1 (2026-12-02)

- A new install asks which Home to start with: Bento, or the one-page Reading layout.

## 2.6.0 (2026-12-02)

- New installs start with Bento, a two-page Home: your book, two apps, clock, this week, up next, calendar, reading time and a photo on page 1; habits, a reading streak, an app and photos on page 2. Your current Home isn't changed.
- Presets lists Bento (default) first and the original Reading layout second.
- The website is now plain black on white, and its layout creator opens on the same Bento layout.

## 2.5.0 (2026-12-03)

- Layout presets: the editor's Presets button offers the reading layout, Bento and Bento, two pages, imports a layout file from Documents/Ink Home/Layouts or Download, and exports your Home as a file. Exports leave out habit history, photo locations, chosen apps and Android widgets.
- A layout creator on the website builds layouts visually or as JSON, checks them, and downloads a file ready to import.
- New Reading time widget: today's minutes against your goal, with the last seven days' total. New Text widget for a title or note.
- Settings › Home grid › Page bar shows the page dots alone, after a title of your own, or after today's reading, above or below the widgets.
- Today's reading in the top bar sits in the middle and is off by default.
- The ☰ menu has eight items; Home is left to the Home button.

## 2.4.0 (2026-12-03)

- New Habit widget: name a habit and tap it on Home to mark today. Grid shows your days (weeks across in a wide card, down in a tall one) with the current streak; Ring shows progress towards a target such as 30 days.
- New Reading streak widget: days in a row you met your reading goal, with your best streak.
- New App widget: one app as a large icon, with or without its name.
- Headings show only when a card has room for them, and the month calendar fills tall cards.

## 2.3.1 (2026-12-03)

- The photo picker says "1 picture" for a folder with one picture.

## 2.3.0 (2026-12-03)

- New Photo widget: show a picture from the tablet, or a folder that changes picture daily or hourly. Fill crops it to the card and Fit shows all of it. Choose the picture in the widget's details, or tap an empty Photo on Home.
- Widgets use their card better: the clock grows and centres, This week becomes a bar chart, the current book's cover and Up next covers grow with the card, the battery centres, and a narrow Favourites column shows larger icons without cut-off names.

## 2.2.1 (2026-12-03)

- The Bento layout shows a large clock, this week's reading, a tall Up next cover, the calendar and a battery meter. It no longer shows the week twice.

## 2.2.0 (2026-12-03)

- Home can have several pages. Swipe sideways or tap the dots to change page; page keys work too, and Home on a later page returns to the first. In the editor, a page bar switches pages and adds or removes them.
- Settings › Top & bottom bars: move the bottom bar's buttons into a ☰ menu at the end of the top bar, and choose whether the top bar shows the time, today's reading, notifications, Wi‑Fi and battery. The top bar lines up with Home's side margins, and its control-panel icon is gone (tap the bar instead).
- Settings › Home grid › Space between widgets turns Home into separate cards.
- The editor's Reset offers a Bento layout alongside the reading layout.
- A slow sideways swipe on Home no longer opens the editor.

## 2.1.4 (2026-12-03)

- On Boox, the "set successfully" notice no longer appears while you read or use Home. The sleep picture is handed to Boox only when you choose Book or a Picture in Settings › Sleep screen; after that Ink Home updates the picture in place and Boox shows the latest one each time it sleeps.
- In the Home editor, the widget details panel keeps its scroll position as you change settings.
- A bordered reading-goal ring fills its grid cell, so its border lines up with the widgets around it.

## 2.1.3 (2026-12-03)

- In the Home editor, widget details show Width and Height as rows with − and + under Move, instead of a separate Resize page. Each tap goes to the next size the widget supports and has room for.

## 2.1.2 (2026-12-02)

- On Boox, the "set successfully" notice no longer appears as you read. While a book is open, the sleep screen is handed to Boox when you change books and at most every 15 minutes, and again when you return Home.
- The book sleep screen has a larger cover and no longer shows "Ink Home · asleep".
- Refresh edge stays in place when you switch apps instead of being redrawn, which could leave a faint square on e-ink. A drag also cleans up after itself.

## 2.1.1 (2026-12-02)

- On Boox, the sleep screen follows your progress while a book is still open. It updates a few seconds after a page turn in the built-in reader, and within a minute in other readers, so you no longer need to close the book before sleeping.

## 2.1.0 (2026-12-02)

- On Boox, the sleep screen picture is set automatically and follows your reading progress. There is no longer a step in Boox Storage. The picture now lives directly in Pictures.
- Settings has a Wallpaper & sleep screen page. The two options moved there from Appearance and System shell.

## 2.0.0 (2026-11-28)

- Settings adds custom bindings for hardware keys, reader tap zones and swipes. Existing page controls keep their defaults on upgrade.
- The quick panel checks device capabilities and connected audio outputs when opened.
- Wide Favourite apps widgets reserve room for app names. Older Home layouts retain their border choices, and widget previews have padding inside the frame. The Wi-Fi quick tile shows the connected signal level.

- Drag Home widgets to move them or drag any selected corner to resize. Tap a widget for its compact header, then open the info button for width and height, styles and other options. The grouped widget picker follows the pages preference and includes a square reading-goal ring. Settings › Home grid controls the grid size and default widget borders.
- Home gains a one-screen widget editor with live previews, discrete movement and resizing, component-specific variants and a resettable reading preset. Existing section settings and Android widget bindings migrate into the layout.
- The Library adds measured cover grids and lists. Reading stats combine daily minutes, a week chart and a monthly calendar.
- The Folio interface adapts to monochrome e-ink, colour e-ink and LCD/OLED. Display type, text size and interface size can be adjusted separately. LCD and OLED users can follow the system theme.
- EPUB and TXT reading gains Literata, redesigned contents and text controls, and position-preserving pagination when layout or typography changes.
- Refresh edge starts tucked halfway down the screen edge. Tap to clean, hold for its menu, or drag the tab and release to tuck it against the nearest side. Saved positions carry over for each rotation, as do per-app Hide choices. Ink Shell supports per-app visibility.
- Clean screen and Refresh edge request a strong full refresh (GC 98) on Boox, matching the periodic page clean. Manual cleans can fall back to a black-and-white flash.
- Sleep artwork uses the panel dimensions. Select the generated image in the device’s screensaver settings. Boox users need to repeat this when the image changes.
- The debug package installs as **Ink Home dev** alongside the signed release, with separate data and permissions.
