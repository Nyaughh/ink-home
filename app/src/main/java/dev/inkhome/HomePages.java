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
