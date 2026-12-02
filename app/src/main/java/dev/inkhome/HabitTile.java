package dev.inkhome;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.TextView;

import dev.inkhome.folio.core.TypeScale;

import java.time.LocalDate;
import java.time.format.DateTimeFormatter;
import java.time.format.FormatStyle;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.TreeSet;

/** A habit you mark each day: a grid of days with the current streak, or a ring towards a target. */
final class HabitTile extends DataTile {
    static final String NAME = "name", MARKS = "marks", TARGET = "target", START = "start";

    static final HomeComponent COMPONENT = new BuiltinTile("habit", R.string.home_habit, 1, 1,
            HabitTile::new, 0, "grid", "ring") {
        @Override public Map<String, String[]> options() {
            Map<String, String[]> options = new LinkedHashMap<>();
            options.put("borders", super.options().get("borders"));
            options.put(TARGET, new String[]{"30", "7", "14", "21", "60", "100"});
            return options;
        }
        @Override public String optionName(MainActivity host, String key) {
            return TARGET.equals(key) ? host.getString(R.string.home_habit_target) : super.optionName(host, key);
        }
        @Override void configureNew(MainActivity host, HomeLayout.Item item, Runnable ready) {
            item.settings.putIfAbsent(START, Long.toString(LocalDate.now().toEpochDay()));
            item.settings.putIfAbsent(NAME, host.getString(R.string.home_habit_default_name));
            ready.run();
        }
        @Override void details(MainActivity host, HomeLayout.Item item, Detail add, Runnable refresh) {
            add.row(host.getString(R.string.home_habit_name), HabitTile.name(host, item), () ->
                    host.sheets.prompt(host.getString(R.string.home_habit_name), HabitTile.name(host, item), value -> {
                        String trimmed = value.trim();
                        if (!trimmed.isEmpty()) item.settings.put(NAME, trimmed);
                        refresh.run();
                    }));
        }
    };

    private HabitTile(MainActivity host, HomeLayout.Item item, boolean preview, int width, int height) {
        super(host, item, preview, width, height);
        long today = LocalDate.now().toEpochDay();
        TreeSet<Long> marks = Habits.parse(item.settings.get(MARKS));
        if ("ring".equals(item.variant)) ring(marks, today);
        else grid(marks, today);
        tile.setContentDescription(name(a, item) + ", " + a.getResources().getQuantityString(
                R.plurals.home_habit_streak, Habits.streak(marks::contains, today), Habits.streak(marks::contains, today))
                + (marks.contains(today) ? ", " + a.getString(R.string.home_habit_done_today) : ""));
        if (!preview) action(() -> HomeLayout.updateSaved(a, item.key,
                saved -> saved.settings.put(MARKS, Habits.toggle(saved.settings.get(MARKS), today))));
    }

    static String name(MainActivity host, HomeLayout.Item item) {
        String name = item.settings.get(NAME);
        return name == null || name.isEmpty() ? host.getString(R.string.home_habit_default_name) : name;
    }

    private int target() {
        try { return Math.max(1, Integer.parseInt(item.settings.getOrDefault(TARGET, "30"))); }
        catch (NumberFormatException e) { return 30; }
    }

    private long start(TreeSet<Long> marks, long today) {
        try { return Long.parseLong(item.settings.get(START)); }
        catch (Exception e) { return marks.isEmpty() ? today : marks.first(); }
    }

    /** Name and streak on one line, only when the card has room for it as well as the content. */
    private int header(String right, int needBelow) {
        TextView title = ink.oneLine(ink.text(name(a, item), TypeScale.LABEL, ink.TEXT));
        title.setTypeface(title.getTypeface(), android.graphics.Typeface.BOLD);
        TextView count = ink.oneLine(ink.text(right, TypeScale.LABEL, ink.TEXT2));
        int h = Math.max(measuredHeight(title), measuredHeight(count));
        if (height - h < needBelow || width < ink.dp(72)) return 0;
        LinearLayout row = ink.row();
        row.addView(title, ink.weight(1));
        row.addView(count, ink.m(-2, -2, 6, 0, 0, 0));
        tile.addView(row, new LinearLayout.LayoutParams(-1, h));
        return h + ink.dp(4);
    }

    private void grid(TreeSet<Long> marks, long today) {
        int streak = Habits.streak(marks::contains, today);
        int gap = Math.max(1, ink.dp(compact ? 2 : 3));
        int used = header(a.getString(R.string.home_habit_short_streak, streak), ink.dp(20));
        int room = height - used;
        // A wide card lays weeks left to right (days top to bottom); a square or tall one
        // puts seven days across and stacks weeks downwards. The current week is always last.
        boolean across = width > room * 3 / 2;
        int cell, weeks;
        if (across) {
            // In a short card the gaps give way before the boxes do.
            gap = Math.max(1, Math.min(gap, room / 40));
            cell = Math.max(1, (room - 6 * gap) / 7);
            weeks = Math.max(1, Math.min(26, (width + gap) / (cell + gap)));
        } else {
            cell = Math.max(1, (width - 6 * gap) / 7);
            weeks = Math.max(1, Math.min(26, (room + gap) / (cell + gap)));
            if (weeks * (cell + gap) - gap > room) cell = Math.max(1, (room - (weeks - 1) * gap) / weeks);
        }
        LocalDate now = LocalDate.ofEpochDay(today);
        LocalDate weekStart = now.with(java.time.temporal.TemporalAdjusters.previousOrSame(
                a.store.weekStartsMonday() ? java.time.DayOfWeek.MONDAY : java.time.DayOfWeek.SUNDAY));
        long first = weekStart.toEpochDay() - 7L * (weeks - 1);
        long started = start(marks, today);
        LinearLayout rows = across ? ink.row() : ink.col();
        rows.setGravity(Gravity.CENTER);
        for (int w = 0; w < weeks; w++) {
            LinearLayout row = across ? ink.col() : ink.row();
            for (int d = 0; d < 7; d++) {
                long day = first + 7L * w + d;
                View box = new View(a);
                // Done days are filled and today has a heavier outline. Days before the habit
                // started and later this week are faint, so they read as "not yet", not as missed.
                boolean done = marks.contains(day);
                boolean counted = day <= today && (day >= started || done);
                android.graphics.drawable.GradientDrawable face = new android.graphics.drawable.GradientDrawable();
                if (counted) {
                    face.setColor(done ? ink.TEXT : ink.PAPER);
                    face.setStroke(day == today ? ink.folio.rule * 2 : ink.folio.rule, ink.TEXT);
                    box.setBackground(face);
                } else {
                    // A small dot: a place in the grid, without looking like a missed day.
                    face.setShape(android.graphics.drawable.GradientDrawable.OVAL);
                    face.setColor(ink.TEXT2);
                    int inset = Math.max(0, cell * 2 / 5);
                    box.setBackground(new android.graphics.drawable.InsetDrawable(face, inset));
                }
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(cell, cell);
                if (d > 0) {
                    if (across) lp.topMargin = gap;
                    else lp.setMarginStart(gap);
                }
                row.addView(box, lp);
            }
            LinearLayout.LayoutParams lp = across ? new LinearLayout.LayoutParams(cell, -2)
                    : new LinearLayout.LayoutParams(-2, cell);
            if (w > 0) {
                if (across) lp.setMarginStart(gap);
                else lp.topMargin = gap;
            }
            rows.addView(row, lp);
        }
        tile.setGravity(Gravity.CENTER_HORIZONTAL);
        tile.addView(rows, new LinearLayout.LayoutParams(-1, 0, 1));
    }

    private void ring(TreeSet<Long> marks, long today) {
        int target = target();
        long start = start(marks, today);
        int done = Math.min(target, Habits.doneSince(marks, start, today));
        float fraction = done / (float) target;
        tile.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout row = ink.row();
        row.setGravity(Gravity.CENTER_VERTICAL);
        int side = Math.min(height, width / 3);
        if (side >= ink.dp(28)) {
            View ring = new View(a) {
                final Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG);
                @Override protected void onDraw(Canvas canvas) {
                    float d = Math.min(getWidth(), getHeight());
                    float stroke = Math.max(2, d / 12);
                    pen.setStyle(Paint.Style.STROKE);
                    pen.setStrokeWidth(stroke);
                    pen.setColor(ink.folio.palette.rule);
                    canvas.drawCircle(getWidth() / 2f, getHeight() / 2f, (d - stroke) / 2, pen);
                    pen.setColor(ink.TEXT);
                    float l = (getWidth() - d) / 2 + stroke / 2, t = (getHeight() - d) / 2 + stroke / 2;
                    canvas.drawArc(l, t, l + d - stroke, t + d - stroke, -90, 360 * fraction, false, pen);
                    pen.setStyle(Paint.Style.FILL);
                    pen.setTextAlign(Paint.Align.CENTER);
                    pen.setTextSize(d / 4.2f);
                    String percent = Math.round(fraction * 100) + "%";
                    canvas.drawText(percent, getWidth() / 2f, getHeight() / 2f - (pen.descent() + pen.ascent()) / 2, pen);
                }
            };
            row.addView(ring, ink.m(side, side, 0, 0, 10, 0));
        }
        LinearLayout text = ink.col();
        TextView title = label(name(a, item), compact ? TypeScale.BODY : TypeScale.BODY_LG, 2);
        title.setTypeface(title.getTypeface(), android.graphics.Typeface.BOLD);
        text.addView(title);
        TextView progress = label(a.getString(R.string.home_habit_progress, done, target), TypeScale.META, 1);
        text.addView(progress);
        String since = LocalDate.ofEpochDay(start).format(DateTimeFormatter.ofLocalizedDate(FormatStyle.MEDIUM));
        TextView started = label(a.getString(R.string.home_habit_since, since), TypeScale.META, 1);
        started.setTextColor(ink.TEXT2);
        text.addView(started);
        // Drop the start date, then the progress line, when the card is short.
        if (measuredHeight(text) > height) text.removeView(started);
        if (measuredHeight(text) > height) text.removeView(progress);
        row.addView(text, ink.weight(1));
        tile.addView(row, new LinearLayout.LayoutParams(-1, -2));
    }
}
