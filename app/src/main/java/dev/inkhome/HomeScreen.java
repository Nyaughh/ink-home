package dev.inkhome;

import android.widget.LinearLayout;

final class HomeScreen implements Screen {
    @Override public void build(MainActivity host) {
        LinearLayout page = host.page();
        int margin = host.ink.dp(host.ink.folio.windowClass().margin);
        page.setPadding(margin, host.ink.dp(16), margin, host.ink.dp(8));
        host.applyWallpaper();
        host.homeSetupShown = SetupScreen.addHomeCallout(host, page);
        if (!host.hasFileAccess() && !host.homeSetupShown) {
            page.addView(dev.inkhome.folio.widget.Callout.create(host.ink.folio,
                    host.getString(R.string.ui_show_your_books), host.getString(R.string.ui_let_ink_home_read_your_book_files),
                    host.getString(R.string.ui_allow_file_access), v -> host.requestFileAccess()));
        }
        if (host.homeEditor.active()) {
            for (int i = 0; i < page.getChildCount(); i++) page.getChildAt(i).setEnabled(false);
            host.homeEditor.show(page);
        } else {
            page.setOnLongClickListener(v -> { host.editHome(); return true; });
            HomeLayout layout = HomeLayout.load(host);
            host.homePage = layout.clampPage(host.homePage);
            HomeGrid grid = new HomeGrid(host, layout, host.homePage, null, host::editHome, null);
            android.view.View bar = HomePages.bar(host, layout.pages, host.homePage);
            boolean top = host.store.pageBarTop();
            LinearLayout.LayoutParams barParams = new LinearLayout.LayoutParams(-1, -2);
            if (top) barParams.bottomMargin = host.ink.dp(6);
            else barParams.topMargin = host.ink.dp(4);
            if (bar != null && top) page.addView(bar, barParams);
            if (layout.pages <= 1) {
                page.addView(grid, new LinearLayout.LayoutParams(-1, 0, 1));
                if (bar != null && !top) page.addView(bar, barParams);
                return;
            }
            int pages = layout.pages;
            Runnable previous = () -> { if (host.homePage > 0) host.showHomePage(host.homePage - 1); };
            Runnable next = () -> { if (host.homePage < pages - 1) host.showHomePage(host.homePage + 1); };
            // Page keys and reader-style controls turn Home pages too.
            host.pagePrev = previous;
            host.pageNext = next;
            android.widget.FrameLayout swipes = HomePages.swipes(host, previous, next);
            swipes.addView(grid, new android.widget.FrameLayout.LayoutParams(-1, -1));
            page.addView(swipes, new LinearLayout.LayoutParams(-1, 0, 1));
            if (bar != null && !top) page.addView(bar, barParams);
        }
    }
}
