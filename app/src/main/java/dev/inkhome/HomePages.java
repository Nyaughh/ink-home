package dev.inkhome;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.MotionEvent;
import android.view.View;
import android.view.accessibility.AccessibilityNodeInfo;
import android.widget.FrameLayout;

import java.util.function.IntConsumer;

/** Swipes and page dots for a Home with more than one page. */
final class HomePages {
    private HomePages() {}

    /** Passes taps and holds to the widgets; a clear horizontal swipe turns the page instead. */
    static FrameLayout swipes(MainActivity host, Runnable previous, Runnable next) {
        int slop = android.view.ViewConfiguration.get(host).getScaledTouchSlop();
        return new FrameLayout(host) {
            float x, y;
            boolean swiping;
            @Override public boolean dispatchTouchEvent(MotionEvent event) {
                int action = event.getActionMasked();
                if (action == MotionEvent.ACTION_DOWN) { x = event.getX(); y = event.getY(); swiping = false; }
                float dx = event.getX() - x, dy = event.getY() - y;
                // Once a drag is clearly sideways, cancel it for the widgets so a slow swipe
                // never becomes a long press, then keep the rest of the gesture here.
                if (!swiping && action == MotionEvent.ACTION_MOVE
                        && Math.abs(dx) > 2 * slop && Math.abs(dx) > 2 * Math.abs(dy)) {
                    swiping = true;
                    MotionEvent cancel = MotionEvent.obtain(event);
                    cancel.setAction(MotionEvent.ACTION_CANCEL);
                    super.dispatchTouchEvent(cancel);
                    cancel.recycle();
                }
                if (swiping) {
                    if (action == MotionEvent.ACTION_UP && Math.abs(dx) > host.ink.dp(48)) {
                        (dx > 0 ? previous : next).run();
                    }
                    return true;
                }
                if (action == MotionEvent.ACTION_UP
                        && Math.abs(dx) > host.ink.dp(48) && Math.abs(dx) > 2 * Math.abs(dy)) {
                    // A quick flick may arrive with no move events in between.
                    MotionEvent cancel = MotionEvent.obtain(event);
                    cancel.setAction(MotionEvent.ACTION_CANCEL);
                    super.dispatchTouchEvent(cancel);
                    cancel.recycle();
                    (dx > 0 ? previous : next).run();
                    return true;
                }
                return super.dispatchTouchEvent(event);
            }
        };
    }

    /**
     * The page bar: page dots, optionally after a title of your own or today's reading.
     * Returns null when there is nothing to show (one page and dots only).
     */
    static android.view.View bar(MainActivity host, int pages, int current) {
        String content = host.store.pageBar();
        boolean dots = pages > 1;
        String text = null;
        if ("title".equals(content)) {
            text = host.store.pageBarTitle();
            if (text.isEmpty()) text = null;
        } else if ("reading".equals(content)) {
            text = host.readingTodayLabel();
        }
        if (text == null && !dots) return null;
        android.widget.LinearLayout row = host.ink.row();
        row.setGravity(android.view.Gravity.CENTER_VERTICAL | (text == null ? android.view.Gravity.CENTER_HORIZONTAL : 0));
        if (text != null) {
            boolean title = "title".equals(content);
            android.widget.TextView label = host.ink.oneLine(host.ink.text(text,
                    title ? dev.inkhome.folio.core.TypeScale.TITLE_SM : dev.inkhome.folio.core.TypeScale.BODY, host.ink.TEXT));
            if (title) label.setTypeface(label.getTypeface(), android.graphics.Typeface.BOLD);
            else {
                label.setBackground(host.ink.pressable());
                label.setOnClickListener(v -> host.go(MainActivity.Screen.STATS));
            }
            row.addView(label, new android.widget.LinearLayout.LayoutParams(-2, -2, 0));
        }
        if (dots) {
            android.widget.LinearLayout.LayoutParams lp = new android.widget.LinearLayout.LayoutParams(-2, host.ink.dp(32));
            if (text != null) lp.setMarginStart(host.ink.dp(10));
            row.addView(new Dots(host, host.ink, pages, current, host::showHomePage), lp);
        }
        return row;
    }

    /** One dot per page, the current one filled. Tapping a dot opens that page. */
    static final class Dots extends View {
        private final Ink ink;
        private final int count, current;
        private final IntConsumer open;
        private final Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG);

        Dots(Context context, Ink ink, int count, int current, IntConsumer open) {
            super(context);
            this.ink = ink;
            this.count = count;
            this.current = current;
            this.open = open;
            setContentDescription(context.getString(R.string.editor_page_of, current + 1, count));
            setClickable(true);
            setFocusable(true);
            // Screen readers activate the view as a whole: move to the next page, wrapping.
            setOnClickListener(v -> open.accept((current + 1) % count));
        }

        private int spacing() { return ink.dp(28); }

        /** Wraps to the dots themselves when not stretched, so it can sit beside a title. */
        @Override protected void onMeasure(int widthSpec, int heightSpec) {
            int wanted = count * spacing();
            int width = MeasureSpec.getMode(widthSpec) == MeasureSpec.EXACTLY ? MeasureSpec.getSize(widthSpec)
                    : Math.min(wanted, MeasureSpec.getMode(widthSpec) == MeasureSpec.UNSPECIFIED
                            ? wanted : MeasureSpec.getSize(widthSpec));
            setMeasuredDimension(width, getDefaultSize(ink.dp(32), heightSpec));
        }

        private float centre(int index) {
            return getWidth() / 2f + (index - (count - 1) / 2f) * spacing();
        }

        @Override protected void onDraw(Canvas canvas) {
            float radius = ink.dp(4);
            float y = getHeight() / 2f;
            pen.setColor(ink.TEXT);
            pen.setStrokeWidth(Math.max(1, ink.dp(1.5f)));
            for (int i = 0; i < count; i++) {
                pen.setStyle(i == current ? Paint.Style.FILL : Paint.Style.STROKE);
                canvas.drawCircle(centre(i), y, i == current ? radius : radius - pen.getStrokeWidth() / 2, pen);
            }
        }

        @Override public boolean onTouchEvent(MotionEvent event) {
            if (event.getActionMasked() == MotionEvent.ACTION_DOWN) return true;
            if (event.getActionMasked() != MotionEvent.ACTION_UP) return super.onTouchEvent(event);
            int nearest = 0;
            for (int i = 1; i < count; i++) {
                if (Math.abs(event.getX() - centre(i)) < Math.abs(event.getX() - centre(nearest))) nearest = i;
            }
            // Only taps on or near the dots count.
            if (Math.abs(event.getX() - centre(nearest)) <= spacing()) {
                playSoundEffect(android.view.SoundEffectConstants.CLICK);
                if (nearest != current) open.accept(nearest);
            }
            return true;
        }

        @Override public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
            super.onInitializeAccessibilityNodeInfo(info);
            info.setClassName(android.widget.Button.class.getName());
        }
    }
}
