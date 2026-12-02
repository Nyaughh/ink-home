package dev.inkhome;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * Home layouts as shareable files ("inkHomeLayout": 1). Pages are numbered from 1 in the file;
 * x and y count cells from 0 at the top left. The website's layout creator writes the same format.
 */
final class LayoutPresets {
    static final int VERSION = 1;
    /** Settings that only make sense on one tablet, or are personal, never leave it. */
    private static final Set<String> PRIVATE = Set.of("marks", "start", "widgetId", "source", "app", "readingPreset");

    private LayoutPresets() {}

    /** A layout read from a file, plus the Home look it asks for and anything skipped. */
    static final class Preset {
        String name = "";
        HomeLayout layout;
        final Map<String, String> look = new LinkedHashMap<>();
        final List<String> skipped = new ArrayList<>();
    }

    static String export(HomeLayout layout, String name, Map<String, String> look) {
        try {
            JSONObject doc = new JSONObject();
            doc.put("inkHomeLayout", VERSION);
            doc.put("name", name);
            doc.put("grid", new JSONObject().put("columns", layout.cols).put("rows", layout.rows).put("pages", layout.pages));
            JSONObject lookJson = new JSONObject();
            for (Map.Entry<String, String> entry : look.entrySet()) {
                String v = entry.getValue();
                if ("true".equals(v) || "false".equals(v)) lookJson.put(entry.getKey(), Boolean.parseBoolean(v));
                else lookJson.put(entry.getKey(), v);
            }
            doc.put("look", lookJson);
            JSONArray widgets = new JSONArray();
            for (HomeLayout.Item item : layout.items) {
                if ("android".equals(item.type)) continue;
                JSONObject w = new JSONObject().put("type", item.type).put("style", item.variant)
                        .put("page", item.page + 1).put("x", item.x).put("y", item.y).put("w", item.w).put("h", item.h);
                JSONObject options = new JSONObject();
                for (Map.Entry<String, String> s : item.settings.entrySet()) {
                    if (!PRIVATE.contains(s.getKey())) options.put(s.getKey(), s.getValue());
                }
                if (options.length() > 0) w.put("options", options);
                widgets.put(w);
            }
            doc.put("widgets", widgets);
            return doc.toString(2);
        } catch (JSONException e) {
            throw new IllegalStateException("Cannot write layout", e);
        }
    }

    /** Reads a layout file. Throws with a readable message when the file is not a layout at all. */
    static Preset parse(String text) throws JSONException {
        JSONObject doc = new JSONObject(text);
        if (doc.optInt("inkHomeLayout", 0) != VERSION) throw new JSONException("Not an Ink Home layout (inkHomeLayout: 1)");
        Preset preset = new Preset();
        preset.name = doc.optString("name", "");
        HomeLayout layout = new HomeLayout();
        JSONObject grid = doc.optJSONObject("grid");
        if (grid != null) {
            int cols = grid.optInt("columns", HomeLayout.COLS), rows = grid.optInt("rows", HomeLayout.ROWS);
            if (cols >= HomeLayout.MIN_COLS && cols <= HomeLayout.MAX_COLS && rows >= HomeLayout.MIN_ROWS
                    && rows <= HomeLayout.MAX_ROWS) {
                layout.cols = cols;
                layout.rows = rows;
            } else preset.skipped.add("grid " + cols + " × " + rows);
            layout.pages = Math.max(1, Math.min(HomeLayout.MAX_PAGES, grid.optInt("pages", 1)));
        }
        JSONObject look = doc.optJSONObject("look");
        if (look != null) {
            for (Iterator<String> keys = look.keys(); keys.hasNext(); ) {
                String key = keys.next();
                preset.look.put(key, String.valueOf(look.get(key)));
            }
        }
        JSONArray widgets = doc.optJSONArray("widgets");
        int n = widgets == null ? 0 : widgets.length();
        for (int i = 0; i < n; i++) {
            JSONObject w = widgets.optJSONObject(i);
            if (w == null) continue;
            String type = w.optString("type");
            HomeComponent component = HomeComponents.get(type);
            String where = "#" + (i + 1) + " " + type;
            if (component == null || "android".equals(type)) { preset.skipped.add(where + ": unknown widget"); continue; }
            String style = w.optString("style", component.variants()[0]);
            if (!Arrays.asList(component.variants()).contains(style)) style = component.variants()[0];
            HomeLayout.Item item = new HomeLayout.Item(type, style, w.optInt("x", -1), w.optInt("y", -1),
                    w.optInt("w", 0), w.optInt("h", 0));
            item.page = w.optInt("page", 1) - 1;
            if (item.page < 0 || item.page >= layout.pages) { preset.skipped.add(where + ": no such page"); continue; }
            if (!component.supports(item.w, item.h)) { preset.skipped.add(where + ": size " + item.w + " × " + item.h); continue; }
            if (!layout.fits(item.page, null, item.x, item.y, item.w, item.h)) {
                preset.skipped.add(where + ": overlaps or leaves the grid");
                continue;
            }
            JSONObject options = w.optJSONObject("options");
            if (options != null) {
                for (Iterator<String> keys = options.keys(); keys.hasNext(); ) {
                    String key = keys.next();
                    if (!PRIVATE.contains(key)) item.settings.put(key, String.valueOf(options.get(key)));
                }
            }
            layout.items.add(item);
        }
        preset.layout = layout;
        return preset;
    }

    /** The app's default layout, the first built-in preset. */
    static final String DEFAULT_FILE = "bento-two-pages.json";

    /** Built-in presets from assets/layouts, the default first. Unreadable ones are skipped. */
    static List<Preset> builtIn(android.content.Context c) {
        List<Preset> out = new ArrayList<>();
        try {
            String[] files = c.getAssets().list("layouts");
            if (files == null) return out;
            Arrays.sort(files, (a, b) -> a.equals(DEFAULT_FILE) ? -1 : b.equals(DEFAULT_FILE) ? 1 : a.compareTo(b));
            for (String file : files) {
                try (java.io.InputStream in = c.getAssets().open("layouts/" + file)) {
                    // InputStream.readAllBytes needs Android 13; read by hand for Android 11.
                    java.io.ByteArrayOutputStream bytes = new java.io.ByteArrayOutputStream();
                    byte[] chunk = new byte[8192];
                    for (int n; (n = in.read(chunk)) > 0; ) bytes.write(chunk, 0, n);
                    out.add(parse(bytes.toString("UTF-8")));
                } catch (Exception broken) {
                    android.util.Log.w("LayoutPresets", "Built-in layout " + file + " is invalid", broken);
                }
            }
        } catch (Exception ignored) { }
        return out;
    }

    /** The default layout for a fresh install, or null when it cannot be read. */
    static Preset defaultPreset(android.content.Context c) {
        try {
            List<Preset> all = builtIn(c);
            return all.isEmpty() ? null : all.get(0);
        } catch (Throwable unavailable) {
            return null;
        }
    }

    /** The current look, in the file's terms. */
    static Map<String, String> look(Store store) {
        Map<String, String> look = new LinkedHashMap<>();
        look.put("gap", new String[]{"none", "small", "large"}[Math.max(0, Math.min(2, store.homeGap()))]);
        look.put("borders", String.valueOf(store.widgetBorders()));
        look.put("pageBar", store.pageBar());
        look.put("pageBarTop", String.valueOf(store.pageBarTop()));
        look.put("pageBarTitle", store.pageBarTitle());
        look.put("dock", store.dockInTopBar() ? "menu" : "bottom");
        look.put("topBarTime", String.valueOf(store.topBarShows("time")));
        return look;
    }

    /** The reading layout's look: no gaps or borders, apps in a bottom bar, no clock in the top bar. */
    static Map<String, String> readingLook() {
        Map<String, String> look = new LinkedHashMap<>();
        look.put("gap", "none");
        look.put("borders", "false");
        look.put("pageBar", "dots");
        look.put("pageBarTop", "false");
        look.put("dock", "bottom");
        look.put("topBarTime", "false");
        return look;
    }

    /** Applies a preset's look; keys it does not mention keep their current value. */
    static void applyLook(Store store, Map<String, String> look) {
        String gap = look.get("gap");
        if (gap != null) store.setHomeGap(Math.max(0, Arrays.asList("none", "small", "large").indexOf(gap)));
        if (look.containsKey("borders")) store.setWidgetBorders(Boolean.parseBoolean(look.get("borders")));
        String bar = look.get("pageBar");
        if (bar != null && Arrays.asList("dots", "title", "reading").contains(bar)) store.setPageBar(bar);
        if (look.containsKey("pageBarTop")) store.setPageBarTop(Boolean.parseBoolean(look.get("pageBarTop")));
        if (look.containsKey("pageBarTitle")) store.setPageBarTitle(look.get("pageBarTitle"));
        String dock = look.get("dock");
        if ("menu".equals(dock) || "bottom".equals(dock)) {
            store.setDockInTopBar("menu".equals(dock));
            if ("menu".equals(dock)) store.setStatusBar(true);
        }
        if (look.containsKey("topBarTime")) store.setTopBarShows("time", Boolean.parseBoolean(look.get("topBarTime")));
    }
}
