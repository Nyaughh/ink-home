package dev.inkhome;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.accessibility.AccessibilityNodeInfo;
import android.widget.FrameLayout;

import java.util.function.IntConsumer;

/** Swipes and page dots for Home navigation. */
final class HomePages {
    private HomePages() {}

    /** Detects horizontal and upward swipes before child widgets see a tap or long-press. */
    static final class SwipeTracker {
        private final int slop, threshold;
        private final boolean allowHorizontal, allowUp;
        private float downX, downY;
        private int axis; // 0 = undecided, 1 = horizontal, 2 = vertical up
        private boolean canScrollUp;

        SwipeTracker(int slop, int threshold, boolean allowHorizontal, boolean allowUp) {
            this.slop = slop;
            this.threshold = threshold;
            this.allowHorizontal = allowHorizontal;
            this.allowUp = allowUp;
        }

        /** Returns: 0 = pass to child, 1 = captured, 2 = completed swipe. */
        int onTouch(int action, float x, float y, boolean blockUp,
                    Runnable onRight, Runnable onLeft, Runnable onUp, Runnable cancelChildren) {
            if (action == MotionEvent.ACTION_DOWN) {
                downX = x;
                downY = y;
                axis = 0;
                canScrollUp = allowUp && !blockUp;
                return 0;
            }
            float dx = x - downX, dy = y - downY;
            // Once a drag is clearly directional, cancel it for the children so a slow swipe
            // never becomes a tap or long press, then keep the rest of the gesture here.
            if (axis == 0 && action == MotionEvent.ACTION_MOVE) {
                if (allowHorizontal && Math.abs(dx) > 2 * slop && Math.abs(dx) > 2 * Math.abs(dy)) {
                    axis = 1;
                    if (cancelChildren != null) cancelChildren.run();
                } else if (canScrollUp && dy < -2 * slop && Math.abs(dy) > 2 * Math.abs(dx)) {
                    axis = 2;
                    if (cancelChildren != null) cancelChildren.run();
                }
            }
            if (axis != 0) {
                if (action == MotionEvent.ACTION_UP) {
                    if (axis == 1 && Math.abs(dx) > threshold) {
                        Runnable target = dx > 0 ? onRight : onLeft;
                        if (target != null) target.run();
                    } else if (axis == 2 && dy < -threshold && onUp != null) {
                        onUp.run();
                    }
                    axis = 0;
                    return 2;
                }
                if (action == MotionEvent.ACTION_CANCEL) axis = 0;
                return 1;
            }
            if (action == MotionEvent.ACTION_UP) {
                // A quick flick may arrive with no move events in between.
                if (allowHorizontal && Math.abs(dx) > threshold && Math.abs(dx) > 2 * Math.abs(dy)) {
                    if (cancelChildren != null) cancelChildren.run();
                    Runnable target = dx > 0 ? onRight : onLeft;
                    if (target != null) target.run();
                    return 2;
                }
                if (canScrollUp && dy < -threshold && Math.abs(dy) > 2 * Math.abs(dx)) {
                    if (cancelChildren != null) cancelChildren.run();
                    if (onUp != null) onUp.run();
                    return 2;
                }
            }
            return 0;
        }
    }

    static void cancelChildren(ViewGroup parent, MotionEvent event, java.util.function.Consumer<MotionEvent> dispatch) {
        MotionEvent cancel = MotionEvent.obtain(event);
        cancel.setAction(MotionEvent.ACTION_CANCEL);
        dispatch.accept(cancel);
        cancel.recycle();
    }

    /** Passes taps and holds to the widgets; horizontal and upward swipes trigger Home gestures. */
    static FrameLayout swipes(MainActivity host, Runnable previous, Runnable next, Runnable up) {
        int slop = android.view.ViewConfiguration.get(host).getScaledTouchSlop();
        SwipeTracker tracker = new SwipeTracker(slop, host.ink.dp(48), true, up != null);
        return new FrameLayout(host) {
            @Override public boolean dispatchTouchEvent(MotionEvent event) {
                boolean blockUp = event.getActionMasked() == MotionEvent.ACTION_DOWN
                        && canScrollDown(this, event.getX(), event.getY());
                int state = tracker.onTouch(event.getActionMasked(), event.getX(), event.getY(),
                        blockUp, previous, next, up, () -> cancelChildren(this, event, super::dispatchTouchEvent));
                return state != 0 || super.dispatchTouchEvent(event);
            }
        };
    }

    private static boolean canScrollDown(ViewGroup parent, float x, float y) {
        for (int i = parent.getChildCount() - 1; i >= 0; i--) {
            View child = parent.getChildAt(i);
            if (child.getVisibility() != View.VISIBLE) continue;
            float cx = x + parent.getScrollX() - child.getLeft();
            float cy = y + parent.getScrollY() - child.getTop();
            if (cx < 0 || cy < 0 || cx >= child.getWidth() || cy >= child.getHeight()) continue;
            if (child.canScrollVertically(1)) return true;
            if (child instanceof ViewGroup && canScrollDown((ViewGroup) child, cx, cy)) return true;
        }
        return false;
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
