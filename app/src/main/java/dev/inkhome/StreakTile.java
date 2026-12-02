package dev.inkhome;

import android.view.Gravity;
import android.widget.TextView;

import dev.inkhome.folio.core.TypeScale;

import java.time.LocalDate;
import java.util.Calendar;

/** Days in a row of reading: meeting the daily goal, or any reading when there is no goal. */
final class StreakTile extends DataTile {
    static final HomeComponent COMPONENT = new BuiltinTile("streak", R.string.home_streak, 1, 1,
            StreakTile::new, 0, "default");

    private StreakTile(MainActivity host, HomeLayout.Item item, boolean preview, int width, int height) {
        super(host, item, preview, width, height);
        boolean access = Stats.hasAccess(a);
        if (a.stats == null || !access) {
            readingTimeMessage(access);
            prependHeading(a.getString(R.string.home_streak));
            return;
        }
        long today = LocalDate.now().toEpochDay();
        int goal = a.store.dailyGoal();
        java.util.function.LongPredicate met = day -> {
            int minutes = minutesOn(day);
            return goal > 0 ? minutes >= goal : minutes > 0;
        };
        int streak = Habits.streak(met, today);
        int best = Math.max(streak, Habits.best(met, today, 366));
        tile.setGravity(Gravity.CENTER);
        TextView number = label(Integer.toString(streak), compact ? TypeScale.TITLE : TypeScale.DISPLAY, 1);
        number.setGravity(Gravity.CENTER);
        TextView caption = label(a.getResources().getQuantityString(R.plurals.home_streak_days, streak), TypeScale.META, 1);
        caption.setGravity(Gravity.CENTER);
        TextView record = label(a.getString(R.string.home_streak_best, best), TypeScale.META, 1);
        record.setGravity(Gravity.CENTER);
        record.setTextColor(ink.TEXT2);
        // Number first; then the caption and best only while they fit beneath it.
        int captionHeight = measuredHeight(caption), recordHeight = measuredHeight(record);
        int below = (captionHeight <= height / 3 ? captionHeight : 0)
                + (captionHeight + recordHeight <= height / 2 ? recordHeight : 0);
        if (!naturalHeight()) grow(number, .8f, (height - below) / (float) Math.max(1, height) * .9f);
        tile.addView(number);
        if (below >= captionHeight && captionHeight > 0) tile.addView(caption);
        if (below > captionHeight) tile.addView(record);
        tile.setContentDescription(a.getString(R.string.home_streak) + ", "
                + a.getResources().getQuantityString(R.plurals.home_habit_streak, streak, streak)
                + ", " + a.getString(R.string.home_streak_best, best));
        action(() -> { a.statsTab = "calendar"; a.go(MainActivity.Screen.STATS); });
    }

    private int minutesOn(long epochDay) {
        LocalDate date = LocalDate.ofEpochDay(epochDay);
        Calendar day = Calendar.getInstance();
        day.set(date.getYear(), date.getMonthValue() - 1, date.getDayOfMonth());
        return a.stats.on(day);
    }
}
