package dev.inkhome;

import android.view.Gravity;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;

import dev.inkhome.folio.core.TypeScale;

import java.util.ArrayList;
import java.util.List;

/** One app as a large icon, with its name when the card has room and the style asks for it. */
final class AppTile extends HomeTiles {
    static final String APP = "app";

    static final HomeComponent COMPONENT = new BuiltinTile("app", R.string.home_app, 1, 1,
            AppTile::new, 0, "icon", "named") {
        @Override void details(MainActivity host, HomeLayout.Item item, Detail add, Runnable refresh) {
            MainActivity.App app = find(host, item.settings.get(APP));
            add.row(host.getString(R.string.home_app), app == null ? host.getString(R.string.home_photo_none)
                    : host.displayLabel(app), () -> choose(host, key -> {
                        item.settings.put(APP, key);
                        refresh.run();
                    }));
        }
    };

    private AppTile(MainActivity host, HomeLayout.Item item, boolean preview, int width, int height) {
        super(host, item, preview, width, height);
        tile.setGravity(Gravity.CENTER);
        MainActivity.App app = find(a, item.settings.get(APP));
        if (app == null) {
            TextView prompt = label(a.getString(R.string.home_app_choose), TypeScale.META, 2);
            prompt.setGravity(Gravity.CENTER);
            tile.addView(prompt);
            if (!preview) action(() -> choose(a, key -> HomeLayout.updateSaved(a, item.key, saved -> saved.settings.put(APP, key))));
            return;
        }
        String name = a.displayLabel(app);
        TextView label = label(name, TypeScale.APP_NAME, 1);
        label.setGravity(Gravity.CENTER);
        label.measure(0, 0);
        int labelHeight = label.getMeasuredHeight();
        int gap = ink.dp(6);
        boolean named = "named".equals(item.variant) && height >= labelHeight + gap + ink.dp(24);
        int room = named ? height - labelHeight - gap : height;
        // As large as the card allows, leaving a margin so it reads as an icon rather than a fill.
        int size = Math.max(ink.dp(16), Math.min(width * 7 / 10, room * 8 / 10));
        float density = a.getResources().getDisplayMetrics().density;
        ImageView icon = a.appIcon(app, Math.max(24, Math.round(size / density)));
        tile.addView(icon, new LinearLayout.LayoutParams(size, size));
        if (named) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.topMargin = gap;
            tile.addView(label, lp);
        }
        tile.setContentDescription(name);
        if (!preview) {
            action(() -> a.launch(app));
            tile.setOnLongClickListener(v -> { a.appMenu(app); return true; });
        }
    }

    static MainActivity.App find(MainActivity host, String key) {
        if (key == null) return null;
        for (MainActivity.App app : host.apps) if (app.key.equals(key)) return app;
        return null;
    }

    static void choose(MainActivity host, java.util.function.Consumer<String> picked) {
        List<MainActivity.App> apps = new ArrayList<>(host.apps);
        apps.sort((x, y) -> host.displayLabel(x).compareToIgnoreCase(host.displayLabel(y)));
        String[] labels = new String[apps.size()];
        for (int i = 0; i < labels.length; i++) labels[i] = host.displayLabel(apps.get(i));
        host.choose(host.getString(R.string.home_app), labels, -1, i -> picked.accept(apps.get(i).key));
    }
}
