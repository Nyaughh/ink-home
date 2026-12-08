package dev.inkhome;

import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.TextView;

import dev.inkhome.folio.core.TypeScale;
import java.util.List;

final class FavoriteAppsTile extends HomeTiles {
    static final String ICONS = "icons";
    private static final int LIST_DEFAULT_COUNT = 6;

    static final HomeComponent COMPONENT = new BuiltinTile("apps", R.string.home_settings_apps, 1, 2,
            FavoriteAppsTile::new, R.string.home_settings_app_count, "row", "column", "grid", "list") {
        @Override public java.util.Map<String, String[]> options() {
            java.util.Map<String, String[]> opts = new java.util.LinkedHashMap<>();
            opts.put("borders", super.options().get("borders"));
            opts.put(ICONS, new String[]{"default", "false", "true"});
            opts.put("compact", super.options().get("compact"));
            opts.put("count", super.options().get("count"));
            return opts;
        }

        @Override public String optionName(MainActivity host, String key) {
            return ICONS.equals(key) ? host.getString(R.string.settings_ui_app_icons) : super.optionName(host, key);
        }
    };

    static boolean showIcons(MainActivity host, HomeLayout.Item item) {
        String value = item.settings.get(ICONS);
        if ("true".equals(value)) return true;
        if ("false".equals(value)) return false;
        return host.store.appIcons();
    }

    private FavoriteAppsTile(MainActivity host, HomeLayout.Item item, boolean preview, int width, int height) {
        super(host, item, preview, width, height);

        boolean list = "list".equals(item.variant);
        boolean preset = Boolean.parseBoolean(item.settings.get("readingPreset"));
        boolean vertical = list || item.w == 1 && item.h > 1 || !naturalHeight() && height > width || "column".equals(item.variant);
        boolean presetFace = naturalHeight() && item.x == 0 || item.x == 2 && item.w == 2;
        if (preset && presetFace && !vertical && !compact && !borders && count() == 0
                && fits(160, 0)) {
            presetApps();
            tile.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), 0);
            if (tile.getMeasuredHeight() <= height) return;
            tile.removeAllViews();
        }
        List<MainActivity.App> apps = a.favoriteApps();
        int gutter = preset && item.x == 2 && item.w == 2 ? ink.dp(ink.folio.windowClass().gutter) : 0;
        tile.setPadding(gutter, 0, 0, 0);
        int availableWidth = Math.max(1, width - gutter);
        int remaining = height;
        if (!list) {
            View head = sectionHead(a.getString(R.string.launcher_favorites), compact);
            head.measure(View.MeasureSpec.makeMeasureSpec(availableWidth, View.MeasureSpec.EXACTLY), 0);
            if (naturalHeight() || height >= head.getMeasuredHeight() + ink.dp(36)
                    && (roomForHeading(head.getMeasuredHeight())
                        // A full-width row of apps keeps its heading when one row of icons still fits under it.
                        || !vertical && item.w >= 3 && height >= head.getMeasuredHeight() + ink.dp(56))
                    && availableWidth >= ink.dp(140)) {
                tile.addView(head);
                remaining -= head.getMeasuredHeight();
            }
        }
        if (remaining <= 0 || width <= gutter) return;
        if (apps.isEmpty()) {
            TextView hint = label(a.getString(R.string.launcher_empty_favorites_hint), TypeScale.META, 3);
            hint.setMaxLines(Math.max(1, Math.min(3, remaining / Math.max(1, hint.getLineHeight()))));
            if (preset && !compact && remaining >= hint.getLineHeight() * hint.getMaxLines() + ink.dp(24))
                hint.setPadding(0, ink.dp(14), 0, ink.dp(10));
            tile.addView(hint);
            if (!preview) action(() -> a.go(MainActivity.Screen.APPS));
            return;
        }
        boolean icons = showIcons(a, item);
        int columns = vertical ? 1 : Math.max(1, availableWidth / Math.max(1, ink.dp(compact ? 64 : 84)));
        int requested = Math.min(12, count());
        if (requested > 0) columns = Math.min(columns, requested);
        TextView sample = label("Ag", TypeScale.APP_NAME, 1);
        sample.measure(0, 0);
        int labelHeight = sample.getMeasuredHeight();
        int gap = ink.dp(list ? (compact ? 6 : 10) : compact ? 2 : preset ? 8 : 4);
        int size = Math.min(ink.dp(compact ? (list ? 24 : 28) : (list ? 30 : 40)),
                Math.min(remaining, availableWidth / columns));
        int rowBudget = remaining;
        if (vertical && !naturalHeight()) {
            int capacity = requested > 0 ? requested : (list ? LIST_DEFAULT_COUNT : item.h);
            int wanted = Math.max(1, Math.min(apps.size(), capacity));
            int minStep = list ? Math.max(ink.dp(24), labelHeight + ink.dp(4)) : Math.max(1, ink.dp(18));
            int visible = Math.min(wanted, Math.max(1, remaining / minStep));
            rowBudget = remaining / visible;
            size = Math.min(size, Math.max(1, rowBudget - ink.dp(2)));
        }
        // Reserve a line for the caption before sizing icons in a wide row.
        // Very shallow rows can put the name beside its icon instead.
        int cellWidth = availableWidth / columns;
        int iconRoom = remaining - labelHeight - gap;
        boolean stackedNames = !vertical && cellWidth >= ink.dp(54) && iconRoom >= ink.dp(16);
        if (icons && stackedNames) size = Math.min(size, iconRoom);
        // A narrow column has no room for names beside icons: show larger icons alone instead.
        boolean iconsOnly = !list && icons && vertical && cellWidth < ink.dp(140);
        if (iconsOnly) {
            size = Math.max(size, Math.min(ink.dp(72), Math.min(cellWidth * 3 / 5, rowBudget * 3 / 4)));
        }
        boolean inline = list || !iconsOnly && (vertical || !stackedNames && icons && rowBudget >= labelHeight
                && cellWidth >= ink.dp(72));
        if (inline && (list || !vertical)) {
            size = Math.min(size, Math.max(ink.dp(16), cellWidth - ink.dp(48) - gap));
        }
        boolean names = list || !iconsOnly && (!icons || stackedNames
                || inline && cellWidth >= size + ink.dp(48) && rowBudget >= labelHeight);
        int rowHeight = inline ? Math.max(icons ? size : 0, names ? labelHeight : 0)
                : (icons ? size : 0) + (names ? labelHeight : 0) + (icons && names ? gap : 0);
        int minRowHeight = ink.dp(list && compact ? 36 : 48);
        rowHeight = Math.max(1, Math.min(rowBudget, Math.max(minRowHeight, rowHeight + ink.dp(2))));
        int rows = naturalHeight()
                ? (requested > 0 ? requested : list ? Math.min(apps.size(), LIST_DEFAULT_COUNT) : "grid".equals(item.variant) ? 2 : 1)
                : Math.max(1, remaining / rowHeight);
        if (!vertical && "row".equals(item.variant)) rows = 1;
        int limit = (int) Math.min(apps.size(), (long) columns * rows);
        if (requested > 0) limit = Math.min(limit, requested);
        else if (list) limit = Math.min(limit, LIST_DEFAULT_COUNT);
        for (int first = 0; first < limit; first += columns) {
            LinearLayout row = ink.row();
            tile.addView(row, -1, rowHeight);
            for (int i = first; i < first + columns; i++) {
                if (i >= limit) {
                    row.addView(new View(a), ink.weight(1));
                    continue;
                }
                MainActivity.App app = apps.get(i);
                LinearLayout cell = inline ? ink.row() : ink.col();
                cell.setGravity(inline ? Gravity.CENTER_VERTICAL : Gravity.CENTER);
                cell.setBackground(ink.pressable());
                cell.setContentDescription(a.displayLabel(app));
                if (icons) {
                    LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(size, size);
                    if (names && inline) lp.setMarginEnd(gap);
                    if (names && !inline) lp.bottomMargin = gap;
                    int iconDp = Math.round(size / a.getResources().getDisplayMetrics().density);
                    cell.addView(a.appIcon(app, Math.max(compact ? 24 : list ? 30 : 40, iconDp)), lp);
                }
                if (names) {
                    TextView name = label(a.displayLabel(app), TypeScale.APP_NAME, 1);
                    if (list) name.setSingleLine(true);
                    if (!inline) name.setGravity(Gravity.CENTER);
                    if (inline) cell.addView(name, ink.weight(1));
                    else cell.addView(name, -1, -2);
                }
                row.addView(cell, new LinearLayout.LayoutParams(0, -1, 1));
                if (!preview) {
                    cell.setOnClickListener(v -> a.launch(app));
                    cell.setOnLongClickListener(v -> { a.appMenu(app); return true; });
                }
            }
        }
    }

    private void presetApps() {
        List<MainActivity.App> favs = a.favoriteApps();
        boolean right = item.x == 2 && item.w == 2;
        if (right) tile.setPadding(tile.getPaddingLeft() + ink.dp(ink.folio.windowClass().gutter),
                tile.getPaddingTop(), tile.getPaddingRight(), tile.getPaddingBottom());
        tile.addView(sectionHead(a.getString(R.string.launcher_favorites), false));
        if (favs.isEmpty()) {
            TextView h = ink.muted(a.getString(R.string.launcher_empty_favorites_hint), 14);
            h.setPadding(0, ink.dp(14), 0, ink.dp(10));
            tile.addView(h);
            return;
        }
        boolean icons = showIcons(a, item);
        float width = a.getResources().getConfiguration().screenWidthDp / ink.folio.uiScale;
        if (right) width = (width - ink.folio.windowClass().gutter) / 2;

        int columns = ink.folio.windowClass().columns(width, 88);
        int cellSpace = this.width - tile.getPaddingLeft();
        columns = Math.min(columns, Math.max(1, cellSpace / Math.max(1, ink.dp(60))));
        float height = a.getResources().getConfiguration().screenHeightDp / ink.folio.uiScale;
        int max = columns * (height >= 780 && "grid".equals(item.variant) ? 2 : 1);

        LinearLayout line = null;
        for (int i = 0; i < Math.min(max, favs.size()); i++) {
            if (i % columns == 0) {
                line = ink.row();
                line.setGravity(Gravity.TOP);
                tile.addView(line, ink.m(-1, -2, 0, 2, 0, 0));
            }
            MainActivity.App app = favs.get(i);
            LinearLayout cell = ink.col();
            cell.setGravity(Gravity.CENTER_HORIZONTAL);
            cell.setPadding(ink.dp(2), 0, ink.dp(2), 0);
            cell.setBackground(ink.pressable());
            if (icons) cell.addView(a.appIcon(app, 40));
            TextView t = ink.center(ink.oneLine(ink.text(a.displayLabel(app), TypeScale.APP_NAME, ink.TEXT)));
            t.setPadding(0, icons ? ink.dp(8) : ink.dp(12), 0, icons ? 0 : ink.dp(12));
            cell.addView(t, new LinearLayout.LayoutParams(-1, -2));
            cell.setOnClickListener(v -> a.launch(app));
            cell.setOnLongClickListener(v -> { a.appMenu(app); return true; });
            line.addView(cell, ink.weight(1));
        }
        if (line != null) while (line.getChildCount() < columns) line.addView(new View(a), new LinearLayout.LayoutParams(0, 1, 1f));
    }

}
