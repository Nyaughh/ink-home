package dev.inkhome;

import static org.junit.Assert.*;

import java.util.List;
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
}
