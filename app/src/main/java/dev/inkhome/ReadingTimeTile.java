package dev.inkhome;

import android.view.Gravity;
import android.widget.LinearLayout;
import android.widget.TextView;

import dev.inkhome.folio.core.TypeScale;

import java.util.Calendar;

/** Today's reading time against the daily goal, with the last seven days' total. */
final class ReadingTimeTile extends DataTile {
    static final HomeComponent COMPONENT = new BuiltinTile("today", R.string.home_reading_time, 1, 1,
            ReadingTimeTile::new, 0, "default");

    private ReadingTimeTile(MainActivity host, HomeLayout.Item item, boolean preview, int width, int height) {
        super(host, item, preview, width, height);
        boolean access = Stats.hasAccess(a);
        if (a.stats == null || !access) {
            readingTimeMessage(access);
            prependHeading(a.getString(R.string.home_reading_time));
            return;
        }
        int today = a.stats.today();
        int goal = a.store.dailyGoal();
        int week = 0;
        Calendar day = Calendar.getInstance();
        for (int i = 0; i < 7; i++) {
            week += a.stats.on(day);
            day.add(Calendar.DAY_OF_YEAR, -1);
        }
        tile.setGravity(Gravity.CENTER_VERTICAL);
        // "45 / 45 min" on one line, the number large.
        LinearLayout line = ink.row();
        line.setGravity(Gravity.BOTTOM);
        TextView number = label(Integer.toString(today), compact ? TypeScale.TITLE : TypeScale.DISPLAY, 1);
        number.setIncludeFontPadding(false);
        TextView unit = label(goal > 0 ? a.getString(R.string.home_reading_goal_unit, goal)
                : a.getString(R.string.home_reading_minutes_unit), TypeScale.META, 1);
        unit.setPadding(ink.dp(6), 0, 0, ink.dp(4));
        TextView summary = label(a.getString(R.string.home_reading_week, Stats.hm(a, week)), TypeScale.META, 1);
        summary.setTextColor(ink.TEXT2);
        int summaryHeight = measuredHeight(summary);
        int bar = ink.dp(5);
        boolean showBar = goal > 0 && height >= ink.dp(48);
        int below = (showBar ? bar + ink.dp(6) : 0) + (height >= ink.dp(64) ? summaryHeight : 0);
        if (!naturalHeight()) grow(number, .55f, Math.max(.3f, (height - below) / (float) Math.max(1, height) * .85f));
        line.addView(number);
        if (textWidth(number) + textWidth(unit) <= width) line.addView(unit);
        tile.addView(line);
        if (showBar) tile.addView(ink.progress(Math.min(1f, today / (float) goal), 5), ink.m(-1, -2, 0, 6, 0, 0));
        if (height >= ink.dp(64) && measuredHeight(tile) + summaryHeight <= height) tile.addView(summary);
        tile.setContentDescription(a.getString(R.string.home_reading_time) + ", " + Stats.hm(a, today)
                + (goal > 0 ? " / " + Stats.hm(a, goal) : "") + ", " + a.getString(R.string.home_reading_week, Stats.hm(a, week)));
        action(() -> { a.statsTab = "overview"; a.go(MainActivity.Screen.STATS); });
    }
}
