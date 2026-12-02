package dev.inkhome;

import static org.junit.Assert.*;

import java.util.Set;
import java.util.TreeSet;
import org.junit.Test;

public class HabitsTest {
    @Test public void marksRoundTripAndToggle() {
        assertTrue(Habits.parse(null).isEmpty());
        assertEquals(Set.of(3L, 5L), Habits.parse("5, 3,oops,"));
        String marks = Habits.toggle("", 10);
        assertEquals("10", marks);
        marks = Habits.toggle(marks, 8);
        assertEquals("8,10", marks);
        assertEquals("8", Habits.toggle(marks, 10));
    }

    @Test public void todayInProgressKeepsYesterdaysStreak() {
        TreeSet<Long> days = new TreeSet<>(Set.of(97L, 98L, 99L));
        // Today (100) not done yet: the run up to yesterday still counts.
        assertEquals(3, Habits.streak(days::contains, 100));
        days.add(100L);
        assertEquals(4, Habits.streak(days::contains, 100));
        // A missed day breaks it.
        assertEquals(0, Habits.streak(days::contains, 102));
        assertEquals(0, Habits.streak(new TreeSet<Long>()::contains, 100));
    }

    @Test public void bestRunAndProgressSinceStart() {
        TreeSet<Long> days = new TreeSet<>(Set.of(1L, 2L, 3L, 4L, 10L, 11L, 50L));
        assertEquals(4, Habits.best(days::contains, 60, 100));
        // Only days inside the window count.
        assertEquals(2, Habits.best(days::contains, 60, 55));
        assertEquals(3, Habits.doneSince(days, 10, 60));
        assertEquals(2, Habits.doneSince(days, 10, 11));
    }
}
