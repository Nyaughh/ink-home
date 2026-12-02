package dev.inkhome;

import android.graphics.Bitmap;
import android.graphics.ColorMatrix;
import android.graphics.ColorMatrixColorFilter;
import android.view.Gravity;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;

import dev.inkhome.folio.core.DisplayClass;
import dev.inkhome.folio.core.TypeScale;

import java.io.File;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.function.Consumer;

/** A picture from the tablet, or a folder of pictures that changes daily or hourly. */
final class PhotoTile extends HomeTiles {
    static final String SOURCE = "source", CHANGE = "change";

    static final HomeComponent COMPONENT = new BuiltinTile("photo", R.string.home_photo, 1, 1,
            PhotoTile::new, 0, "fill", "fit") {
        @Override boolean fullBleed() { return true; }
        @Override boolean displaysCovers(MainActivity host, HomeLayout.Item item) { return true; }
        @Override public Map<String, String[]> options() {
            // Borders yes; compact spacing means nothing for an edge-to-edge picture.
            Map<String, String[]> options = new LinkedHashMap<>();
            options.put("borders", super.options().get("borders"));
            options.put(CHANGE, new String[]{"daily", "hourly"});
            return options;
        }
        @Override public String optionName(MainActivity host, String key) {
            return CHANGE.equals(key) ? host.getString(R.string.home_photo_change) : super.optionName(host, key);
        }
        @Override void details(MainActivity host, HomeLayout.Item item, Detail add, Runnable refresh) {
            add.row(host.getString(R.string.home_photo_picture), describe(host, item.settings.get(SOURCE)),
                    () -> choose(host, item.settings.get(SOURCE), path -> {
                        item.settings.put(SOURCE, path);
                        refresh.run();
                    }));
        }
    };

    /** Decoded pictures by path and size, so redrawing Home does not decode again. */
    private static final Map<String, Bitmap> CACHE = new LinkedHashMap<String, Bitmap>(8, .75f, true) {
        @Override protected boolean removeEldestEntry(Map.Entry<String, Bitmap> eldest) { return size() > 6; }
    };

    private PhotoTile(MainActivity host, HomeLayout.Item item, boolean preview, int width, int height) {
        super(host, item, preview, width, height);
        File picture = current(item.settings.get(SOURCE), item.settings.getOrDefault(CHANGE, "daily"),
                System.currentTimeMillis());
        if (picture == null) {
            empty();
            return;
        }
        tile.setGravity(Gravity.CENTER);
        ImageView image = new ImageView(a);
        image.setScaleType("fit".equals(item.variant) ? ImageView.ScaleType.FIT_CENTER : ImageView.ScaleType.CENTER_CROP);
        image.setContentDescription(picture.getName());
        if (ink.folio.displayClass == DisplayClass.MONO_EINK) {
            ColorMatrix grey = new ColorMatrix();
            grey.setSaturation(0f);
            image.setColorFilter(new ColorMatrixColorFilter(grey));
        }
        tile.addView(image, new LinearLayout.LayoutParams(-1, -1));
        int w = Math.max(1, Math.min(width, 1200)), h = naturalHeight() ? w : Math.max(1, Math.min(height, 1600));
        String key = picture.getAbsolutePath() + "@" + picture.lastModified() + ":" + w + "x" + h;
        Bitmap cached;
        synchronized (CACHE) { cached = CACHE.get(key); }
        if (cached != null) image.setImageBitmap(cached);
        else a.thumbs.execute(() -> {
            Bitmap decoded = SleepScreen.preview(picture, w, h);
            if (decoded == null) return;
            synchronized (CACHE) { CACHE.put(key, decoded); }
            a.ui.post(() -> image.setImageBitmap(decoded));
        });
        if (!preview) action(() -> chooseFromHome(a, item));
    }

    private void empty() {
        tile.setGravity(Gravity.CENTER);
        TextView prompt = label(a.getString(R.string.home_photo_choose), TypeScale.META, 2);
        prompt.setGravity(Gravity.CENTER);
        tile.addView(prompt);
        if (!preview) action(() -> chooseFromHome(a, item));
    }

    // ---------------------------------------------------------------- sources

    static boolean isPicture(File f) {
        String n = f.getName().toLowerCase(Locale.ROOT);
        return !n.startsWith(".") && (n.endsWith(".jpg") || n.endsWith(".jpeg") || n.endsWith(".png")
                || n.endsWith(".webp") || n.endsWith(".bmp"));
    }

    /** The pictures directly inside a folder, by name. */
    static List<File> folder(File dir) {
        File[] kids = dir.listFiles();
        if (kids == null) return Collections.emptyList();
        List<File> out = new ArrayList<>();
        for (File f : kids) if (f.isFile() && isPicture(f)) out.add(f);
        out.sort((x, y) -> x.getName().compareToIgnoreCase(y.getName()));
        return out;
    }

    /** Which picture to show now: the file itself, or a folder's picture for this day or hour. */
    static File current(String source, String change, long now) {
        if (source == null || source.isEmpty()) return null;
        File f = new File(source);
        if (f.isFile()) return f;
        if (!f.isDirectory()) return null;
        List<File> pictures = folder(f);
        if (pictures.isEmpty()) return null;
        long step = "hourly".equals(change) ? 3_600_000L : 86_400_000L;
        // Local time, so a daily picture changes at midnight here.
        long local = now + java.util.TimeZone.getDefault().getOffset(now);
        return pictures.get((int) Math.floorMod(local / step, (long) pictures.size()));
    }

    static String describe(MainActivity host, String source) {
        if (source == null || source.isEmpty()) return host.getString(R.string.home_photo_none);
        File f = new File(source);
        if (f.isDirectory()) {
            int count = folder(f).size();
            return host.getResources().getQuantityString(R.plurals.home_photo_folder, count, f.getName(), count);
        }
        return f.getName();
    }

    // ---------------------------------------------------------------- choosing

    /** Folders first (each rotates through its pictures), then single pictures. */
    static void choose(MainActivity host, String selected, Consumer<String> picked) {
        if (!host.hasFileAccess()) {
            host.requestFileAccess();
            return;
        }
        LinearLayout body = host.ink.col();
        body.setPadding(host.ink.dp(16), host.ink.dp(4), host.ink.dp(16), host.ink.dp(12));
        List<File> pictures = SleepScreen.pictures(host);
        Map<File, Integer> folders = new LinkedHashMap<>();
        for (File p : pictures) folders.merge(p.getParentFile(), 1, Integer::sum);
        if (!folders.isEmpty()) {
            body.addView(host.ink.heading(host.getString(R.string.home_photo_folders)));
            for (Map.Entry<File, Integer> folder : folders.entrySet()) {
                String path = folder.getKey().getAbsolutePath();
                boolean on = path.equals(selected);
                LinearLayout row = host.ink.row();
                row.setMinimumHeight(host.ink.dp(48));
                row.setPadding(host.ink.dp(4), 0, host.ink.dp(4), 0);
                row.setBackground(on ? host.ink.stroke(host.ink.PAPER, 8, host.ink.TEXT) : host.ink.pressable());
                row.addView(host.ink.body(host.getResources().getQuantityString(R.plurals.home_photo_folder,
                        folder.getValue(), folder.getKey().getName(), folder.getValue())), host.ink.weight(1));
                row.setOnClickListener(v -> { host.sheets.dismiss(); picked.accept(path); });
                body.addView(row);
                body.addView(host.ink.hair());
            }
        }
        host.pictureGrid(body, selected, pic -> { host.sheets.dismiss(); picked.accept(pic.getAbsolutePath()); });
        host.sheets.custom(host.getString(R.string.home_photo_picture), body);
    }

    /** Tapping a photo on Home changes it right away and saves the layout. */
    private static void chooseFromHome(MainActivity host, HomeLayout.Item item) {
        choose(host, item.settings.get(SOURCE), path -> {
            HomeLayout layout = HomeLayout.load(host);
            for (HomeLayout.Item saved : layout.items) {
                if (saved.key.equals(item.key)) saved.settings.put(SOURCE, path);
            }
            layout.save(host);
            host.render();
        });
    }
}
