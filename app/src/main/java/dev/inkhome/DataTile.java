package dev.inkhome;

import android.view.View;
import android.widget.TextView;

import dev.inkhome.folio.core.TypeScale;

/** Measures candidate faces with the active Folio type and display scale. */
abstract class DataTile extends HomeTiles {
    DataTile(MainActivity host, HomeLayout.Item item, boolean preview, int width, int height) {
        super(host, item, preview, width, height);
    }

    int textWidth(TextView view) {
        view.measure(View.MeasureSpec.UNSPECIFIED, View.MeasureSpec.UNSPECIFIED);
        return view.getMeasuredWidth();
    }

    int measuredHeight(View view) {
        view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY),
                View.MeasureSpec.UNSPECIFIED);
        return view.getMeasuredHeight();
    }

    /**
     * Enlarges a single-line value until it uses the given share of the card's width or height,
     * whichever comes first. Never shrinks it, and stops at three times its size.
     */
    void grow(TextView view, float widthShare, float heightShare) {
        view.setIncludeFontPadding(false);
        int w = textWidth(view), h = view.getMeasuredHeight();
        if (w <= 0 || h <= 0) return;
        float scale = Math.min(width * widthShare / w, height * heightShare / h);
        scale = Math.min(3f, scale);
        if (scale > 1.05f) view.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, view.getTextSize() * scale);
    }

    void prependHeading(String title) {
        TextView heading = ink.oneLine(ink.text(title, TypeScale.LABEL, ink.TEXT2));
        int h = measuredHeight(heading);
        if (measuredHeight(tile) + h <= height && roomForHeading(h)) tile.addView(heading, 0);
    }

    void readingTimeMessage(boolean hasAccess) {
        TextView message = label(a.getString(hasAccess ? R.string.stats_ui_loading_reading_time
                : R.string.stats_ui_turn_on_reading_time), TypeScale.META, 3);
        while (message.getMaxLines() > 1 && measuredHeight(message) > height) {
            message.setMaxLines(message.getMaxLines() - 1);
        }
        tile.addView(message);
    }
}
