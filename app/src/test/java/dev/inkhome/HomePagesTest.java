package dev.inkhome;

import static org.junit.Assert.*;
import static org.mockito.Mockito.*;

import android.view.MotionEvent;
import java.util.List;
import java.util.concurrent.atomic.AtomicInteger;
import org.junit.Test;

public class HomePagesTest {
    private static HomeLayout.Item add(HomeLayout layout, int page, int x, int y, int w, int h) {
        HomeLayout.Item item = new HomeLayout.Item("clock", "default", x, y, w, h);
        item.page = page;
        layout.items.add(item);
        return item;
    }

    @Test public void widgetsOnOtherPagesDoNotBlockSpace() {
        HomeLayout layout = new HomeLayout();
        layout.addPage();
        add(layout, 0, 0, 0, 4, 4);
        assertFalse(layout.fits(0, null, 0, 0, 2, 2));
        assertTrue(layout.fits(1, null, 0, 0, 2, 2));
        HomeLayout.Item second = add(layout, 1, 0, 0, 4, 4);
        assertTrue(layout.fits(second, 0, 0, 4, 4));
    }

    @Test public void moveAndResizeIgnoreOtherPages() {
        HomeLayout layout = new HomeLayout();
        layout.addPage();
        HomeLayout.Item first = add(layout, 0, 0, 0, 4, 4);
        HomeLayout.Item other = add(layout, 1, 0, 4, 4, 4);
        HomeLayout.Placement down = layout.move(first, 0, 1);
        assertNotNull(down);
        down.apply();
        assertEquals(1, first.y);
        // The widget on page 2 at rows 4-7 neither moved nor blocked the move.
        assertEquals(4, other.y);
        HomeLayout.Placement grow = layout.resize(first, 4, 8);
        assertNotNull(grow);
        grow.apply();
        assertEquals(8, first.h);
        assertEquals(4, other.y);
    }

    @Test public void removingAPageDropsItsWidgetsAndShiftsLaterPages() {
        HomeLayout layout = new HomeLayout();
        layout.addPage();
        layout.addPage();
        add(layout, 0, 0, 0, 2, 2);
        HomeLayout.Item middle = add(layout, 1, 0, 0, 2, 2);
        HomeLayout.Item last = add(layout, 2, 0, 0, 2, 2);
        List<HomeLayout.Item> removed = layout.removePage(1);
        assertEquals(List.of(middle), removed);
        assertEquals(2, layout.pages);
        assertEquals(1, last.page);
        assertFalse(layout.items.contains(middle));
        assertEquals(List.of(last), layout.on(1));
    }

    @Test public void theOnlyPageCannotBeRemovedAndPagesAreCapped() {
        HomeLayout layout = new HomeLayout();
        add(layout, 0, 0, 0, 2, 2);
        assertTrue(layout.removePage(0).isEmpty());
        assertEquals(1, layout.pages);
        for (int i = 1; i < HomeLayout.MAX_PAGES; i++) assertEquals(i, layout.addPage());
        assertEquals(-1, layout.addPage());
        assertEquals(HomeLayout.MAX_PAGES, layout.pages);
        assertEquals(HomeLayout.MAX_PAGES - 1, layout.clampPage(99));
        assertEquals(0, layout.clampPage(-3));
    }

    @Test public void gridChangesApplyToEveryPageOrNone() {
        HomeLayout layout = new HomeLayout();
        layout.addPage();
        HomeLayout.Item a = add(layout, 0, 0, 0, 4, 8);
        HomeLayout.Item b = add(layout, 1, 0, 0, 4, 16);
        assertTrue(layout.changeGrid(6, 16));
        assertEquals(6, layout.cols);
        assertEquals(0, a.page);
        assertEquals(1, b.page);
        assertTrue(layout.fits(a, a.x, a.y, a.w, a.h));
        assertTrue(layout.fits(b, b.x, b.y, b.w, b.h));
        // Fill page 2 so it cannot shrink to a 3 x 4 grid; nothing may change.
        layout.items.remove(b);
        for (int y = 0; y < 16; y++) for (int x = 0; x < 6; x++) add(layout, 1, x, y, 1, 1);
        int before = layout.items.size();
        assertFalse(layout.changeGrid(3, 4));
        assertEquals(6, layout.cols);
        assertEquals(16, layout.rows);
        assertEquals(before, layout.items.size());
        assertEquals(0, a.x);
        assertEquals(0, a.y);
    }

    @Test public void copyKeepsPages() {
        HomeLayout layout = new HomeLayout();
        layout.addPage();
        add(layout, 1, 0, 0, 2, 2);
        HomeLayout copy = layout.copy();
        assertEquals(2, copy.pages);
        assertEquals(1, copy.items.get(0).page);
    }

    @Test public void swipeTrackerRecognizesHorizontalAndUpwardGestures() {
        AtomicInteger right = new AtomicInteger();
        AtomicInteger left = new AtomicInteger();
        AtomicInteger up = new AtomicInteger();
        AtomicInteger canceled = new AtomicInteger();
        HomePages.SwipeTracker home = new HomePages.SwipeTracker(8, 48, true, true);

        // Left-to-right swipe.
        assertEquals(0, home.onTouch(MotionEvent.ACTION_DOWN, 50, 200, false, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(1, home.onTouch(MotionEvent.ACTION_MOVE, 90, 204, false, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(2, home.onTouch(MotionEvent.ACTION_UP, 140, 205, false, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(1, right.get());
        assertEquals(0, left.get());
        assertEquals(0, up.get());
        assertEquals(1, canceled.get());

        // Right-to-left quick flick (no move event).
        assertEquals(0, home.onTouch(MotionEvent.ACTION_DOWN, 200, 200, false, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(2, home.onTouch(MotionEvent.ACTION_UP, 100, 205, false, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(1, left.get());
        assertEquals(2, canceled.get());

        // Upward swipe opens menu.
        assertEquals(0, home.onTouch(MotionEvent.ACTION_DOWN, 150, 300, false, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(1, home.onTouch(MotionEvent.ACTION_MOVE, 152, 260, false, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(2, home.onTouch(MotionEvent.ACTION_UP, 152, 200, false, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(1, up.get());
        assertEquals(3, canceled.get());

        // Upward swipe is ignored when a scrollable child owns vertical scroll.
        assertEquals(0, home.onTouch(MotionEvent.ACTION_DOWN, 150, 300, true, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(0, home.onTouch(MotionEvent.ACTION_MOVE, 150, 250, true, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(0, home.onTouch(MotionEvent.ACTION_UP, 150, 200, true, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(1, up.get());

        // Small tap does not fire any gesture.
        assertEquals(0, home.onTouch(MotionEvent.ACTION_DOWN, 100, 100, false, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(0, home.onTouch(MotionEvent.ACTION_UP, 104, 102, false, right::incrementAndGet, left::incrementAndGet, up::incrementAndGet, canceled::incrementAndGet));
        assertEquals(1, right.get());
        assertEquals(1, left.get());
        assertEquals(1, up.get());
    }

    @Test public void dockSwipeTrackerOnlyHandlesUpwardSwipe() {
        AtomicInteger up = new AtomicInteger();
        HomePages.SwipeTracker dock = new HomePages.SwipeTracker(8, 24, false, true);
        assertEquals(0, dock.onTouch(MotionEvent.ACTION_DOWN, 50, 40, false, null, null, up::incrementAndGet, null));
        assertEquals(0, dock.onTouch(MotionEvent.ACTION_MOVE, 150, 40, false, null, null, up::incrementAndGet, null));
        assertEquals(0, dock.onTouch(MotionEvent.ACTION_UP, 150, 40, false, null, null, up::incrementAndGet, null));
        assertEquals(0, up.get());

        assertEquals(0, dock.onTouch(MotionEvent.ACTION_DOWN, 50, 40, false, null, null, up::incrementAndGet, null));
        assertEquals(2, dock.onTouch(MotionEvent.ACTION_UP, 52, 10, false, null, null, up::incrementAndGet, null));
        assertEquals(1, up.get());
    }
}
