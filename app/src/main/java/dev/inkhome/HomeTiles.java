package dev.inkhome;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.view.View;
import android.view.ViewTreeObserver;
import android.widget.LinearLayout;
import android.widget.TextView;

import dev.inkhome.folio.core.TypeScale;

class HomeTiles {
    final MainActivity a;
    final Ink ink;
    final HomeLayout.Item item;
    final boolean compact, borders, preview;
    final LinearLayout tile;
    final int width, height;

    HomeTiles(MainActivity a, HomeLayout.Item item, boolean preview, int width, int height) {
        this.a = a;
        this.item = item;
        this.preview = preview;
        this.width = width;
        this.height = height;
        ink = a.ink;
        compact = Boolean.parseBoolean(item.settings.get("compact"));
        borders = HomeComponent.hasBorder(a, item);
        tile = ink.col();
    }

    boolean naturalHeight() { return height == Integer.MAX_VALUE; }

    /**
     * Headings are worth showing only when the card is wide enough to read them and they take
     * a small share of its height; otherwise the content gets the space.
     */
    boolean roomForHeading(int headingHeight) {
        if (naturalHeight()) return true;
        return width >= ink.dp(110) && headingHeight * 5 <= height;
    }

    boolean fits(int widthUnits, int heightUnits) {
        return width >= ink.dp(widthUnits) && height >= ink.dp(heightUnits);
    }

    View sectionHead(String title, boolean dense) {
        return new dev.inkhome.folio.widget.Structure(ink.folio).sectionHead(title, dense, null, !borders);
    }

    View content() { return tile; }

    int count() {
        try { return Math.max(0, Integer.parseInt(item.settings.get("count"))); }
        catch (NumberFormatException ignored) { return 0; }
    }

    TextView label(String s, TypeScale role, int lines) {
        TextView view = ink.lines(ink.text(s, role, ink.TEXT), lines);
        if (!naturalHeight() && view.getLineHeight() > height) {
            view.setIncludeFontPadding(false);
            float scale = (float) Math.max(0, height - 1) / view.getLineHeight();
            view.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, view.getTextSize() * scale);
        }
        return view;
    }

    void heading(String s) {
        tile.addView(ink.oneLine(ink.text(s, TypeScale.LABEL, ink.TEXT2)));
    }

    void action(Runnable click) {
        tile.setBackground(ink.pressable());
        tile.setOnClickListener(v -> click.run());
    }

    /**
     * Subscribe only while the tile is in the hierarchy, and update only while it can be seen.
     * Home stays in the hierarchy behind other apps and with the screen off; there an update
     * is only noted, and made when Home is next drawn.
     */
    void observe(Runnable update, String... actions) {
        update.run();
        if (preview) return;
        IntentFilter filter = new IntentFilter();
        for (String action : actions) filter.addAction(action);
        boolean[] stale = {false};
        BroadcastReceiver receiver = new BroadcastReceiver() {
            @Override public void onReceive(Context context, Intent intent) {
                if (tile.isShown() && a.interactive()) update.run();
                else stale[0] = true;
            }
        };
        ViewTreeObserver.OnPreDrawListener catchUp = () -> {
            if (!stale[0]) return true;
            stale[0] = false;
            update.run();
            // Skip this frame; the update has already asked for a fresh one.
            return false;
        };
        tile.addOnAttachStateChangeListener(new View.OnAttachStateChangeListener() {
            @Override public void onViewAttachedToWindow(View view) {
                a.registerReceiver(receiver, filter);
                view.getViewTreeObserver().addOnPreDrawListener(catchUp);
                stale[0] = false;
                update.run();
            }
            @Override public void onViewDetachedFromWindow(View view) {
                a.unregisterReceiver(receiver);
                view.getViewTreeObserver().removeOnPreDrawListener(catchUp);
            }
        });
    }
}
