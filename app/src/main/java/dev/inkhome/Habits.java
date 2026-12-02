package dev.inkhome;

import java.util.Set;
import java.util.TreeSet;
import java.util.function.LongPredicate;

/** Days are epoch days (LocalDate.toEpochDay). Marks are stored as a comma-separated list. */
final class Habits {
    private Habits() {}

    static TreeSet<Long> parse(String marks) {
        TreeSet<Long> days = new TreeSet<>();
        if (marks == null || marks.isEmpty()) return days;
        for (String part : marks.split(",")) {
            try { days.add(Long.parseLong(part.trim())); } catch (NumberFormatException ignored) { }
        }
        return days;
    }

    static String format(Set<Long> days) {
        StringBuilder out = new StringBuilder();
        for (long day : new TreeSet<>(days)) {
            if (out.length() > 0) out.append(',');
            out.append(day);
        }
        return out.toString();
    }

    /** Adds or removes one day and returns the new list. */
    static String toggle(String marks, long day) {
        TreeSet<Long> days = parse(marks);
        if (!days.remove(day)) days.add(day);
        return format(days);
    }

    /**
     * Days in a row up to today. Today still counts as "in progress": if it is not done yet,
     * the streak that ended yesterday is kept rather than shown as broken.
     */
    static int streak(LongPredicate done, long today) {
        long day = done.test(today) ? today : today - 1;
        int count = 0;
        while (count < 3660 && done.test(day)) { count++; day--; }
        return count;
    }

    /** The longest run of done days within the last {@code window} days. */
    static int best(LongPredicate done, long today, int window) {
        int best = 0, run = 0;
        for (long day = today - window + 1; day <= today; day++) {
            run = done.test(day) ? run + 1 : 0;
            best = Math.max(best, run);
        }
        return best;
    }

    /** Done days from {@code start} through today. */
    static int doneSince(Set<Long> days, long start, long today) {
        int count = 0;
        for (long day : days) if (day >= start && day <= today) count++;
        return count;
    }
}
