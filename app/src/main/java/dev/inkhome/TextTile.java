package dev.inkhome;

import android.view.Gravity;
import android.widget.TextView;

import dev.inkhome.folio.core.TypeScale;

/** Your own words, such as a title for the page, sized to the card. */
final class TextTile extends DataTile {
    static final String TEXT = "text";

    static final HomeComponent COMPONENT = new BuiltinTile("text", R.string.home_text, 1, 1,
            TextTile::new, 0, "title", "left", "centre") {
        @Override void configureNew(MainActivity host, HomeLayout.Item item, Runnable ready) {
            item.settings.putIfAbsent(TEXT, host.getString(R.string.home_text_default));
            ready.run();
        }
        @Override void details(MainActivity host, HomeLayout.Item item, Detail add, Runnable refresh) {
            add.row(host.getString(R.string.home_text), value(host, item), () ->
                    host.sheets.prompt(host.getString(R.string.home_text), value(host, item), text -> {
                        item.settings.put(TEXT, text.trim());
                        refresh.run();
                    }));
        }
    };

    static String value(MainActivity host, HomeLayout.Item item) {
        String text = item.settings.get(TEXT);
        return text == null ? host.getString(R.string.home_text_default) : text;
    }

    private TextTile(MainActivity host, HomeLayout.Item item, boolean preview, int width, int height) {
        super(host, item, preview, width, height);
        String text = value(a, item);
        boolean title = "title".equals(item.variant);
        int gravity = "centre".equals(item.variant) ? Gravity.CENTER : Gravity.CENTER_VERTICAL | Gravity.START;
        tile.setGravity(gravity);
        TextView view = label(text, title ? TypeScale.TITLE : TypeScale.BODY, title ? 1 : 4);
        view.setGravity(gravity);
        if (title) view.setTypeface(view.getTypeface(), android.graphics.Typeface.BOLD);
        // A title grows to fill a large card; body text keeps a reading size and wraps.
        if (title && !naturalHeight()) grow(view, .95f, .7f);
        tile.addView(view, new android.widget.LinearLayout.LayoutParams(-1, -2));
        tile.setContentDescription(text);
    }
}
