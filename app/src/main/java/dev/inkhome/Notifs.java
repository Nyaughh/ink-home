package dev.inkhome;

import android.app.Notification;
import android.app.PendingIntent;
import android.content.pm.PackageManager;
import android.os.Bundle;
import android.service.notification.NotificationListenerService;
import android.service.notification.StatusBarNotification;

import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.Map;
import java.util.List;

/** Keeps the shade's notifications for Ink Home's status bar and quick panel. */
public class Notifs extends NotificationListenerService {

    interface Listener { void onCount(int count); }

    /** One notification, reduced to what the quick panel shows. */
    static final class Item {
        final String key, app, title, text;
        final long when;
        final PendingIntent open;
        Item(String key, String app, String title, String text, long when, PendingIntent open) {
            this.key = key; this.app = app; this.title = title; this.text = text; this.when = when; this.open = open;
        }
    }

    private static volatile int count = -1;
    private static volatile List<Item> items = Collections.emptyList();
    private static volatile Listener listener;
    private static volatile Notifs instance;

    /**
     * Set when notifications changed while nobody was showing them. Counting asks the system for
     * every notification and looks up each app's name, so with Home in the background (or the
     * screen off) it waits until the count is next wanted.
     */
    private static volatile boolean stale;

    /** -1 when Ink Home has no notification access. */
    static int count() { freshen(); return count; }

    /** Clearable notifications, newest first. */
    static List<Item> items() { freshen(); return items; }

    static void setListener(Listener l) {
        listener = l;
        if (l != null) freshen();
    }

    private static void freshen() {
        Notifs n = instance;
        if (stale && n != null) n.recount();
    }

    private void changed() {
        if (listener == null) stale = true;
        else recount();
    }

    static void dismiss(String key) {
        Notifs n = instance;
        if (n != null) try { n.cancelNotification(key); } catch (Exception ignored) { }
    }

    // Android cannot restore a cancelled notification. Hide it in the launcher during
    // the Undo window and cancel only that exact posting when the notice expires.
    private static final Map<String, Long> staged = new HashMap<>();

    static List<Item> stageClear() {
        List<Item> removed = new ArrayList<>(items);
        for (Item item : removed) staged.put(item.key, item.when);
        if (instance != null) instance.recount();
        return removed;
    }

    static void finishClear(List<Item> removed, boolean cancel) {
        Notifs n = instance;
        Map<String, Long> batch = new HashMap<>();
        for (Item item : removed) {
            if (staged.remove(item.key, item.when)) batch.put(item.key, item.when);
        }
        if (cancel && n != null) {
            try {
                for (StatusBarNotification current : n.getActiveNotifications()) {
                    Long when = batch.get(current.getKey());
                    if (when != null && when == current.getPostTime()) n.cancelNotification(current.getKey());
                }
            } catch (RuntimeException ignored) { }
        }
        if (n != null) n.recount();
    }

    static boolean setQuiet(boolean enabled) {
        Notifs service = instance;
        if (service == null) return false;
        try {
            service.requestListenerHints(enabled ? HINT_HOST_DISABLE_NOTIFICATION_EFFECTS : 0);
            new Store(service).setQuiet(enabled);
            return true;
        } catch (RuntimeException denied) {
            return false;
        }
    }

    @Override public void onListenerConnected() {
        instance = this;
        if (new Store(this).quiet()) setQuiet(true);
        recount();
    }
    @Override public void onListenerDisconnected() { instance = null; count = -1; items = Collections.emptyList(); notifyListener(); }
    @Override public void onNotificationPosted(StatusBarNotification sbn) { changed(); }
    @Override public void onNotificationRemoved(StatusBarNotification sbn) { changed(); }

    private void recount() {
        stale = false;
        List<Item> out = new ArrayList<>();
        try {
            PackageManager pm = getPackageManager();
            for (StatusBarNotification s : getActiveNotifications()) {
                Long hidden = staged.get(s.getKey());
                if (hidden != null && hidden == s.getPostTime()) continue;
                Notification no = s.getNotification();
                boolean ongoing = (no.flags & Notification.FLAG_ONGOING_EVENT) != 0;
                boolean summary = (no.flags & Notification.FLAG_GROUP_SUMMARY) != 0;
                if (ongoing || summary || !s.isClearable()) continue;
                Bundle ex = no.extras;
                CharSequence title = ex.getCharSequence(Notification.EXTRA_TITLE);
                CharSequence text = ex.getCharSequence(Notification.EXTRA_TEXT);
                String app;
                try {
                    app = String.valueOf(pm.getApplicationLabel(pm.getApplicationInfo(s.getPackageName(), 0)));
                } catch (Exception e) {
                    app = s.getPackageName();
                }
                out.add(new Item(s.getKey(), app, title == null ? app : title.toString(), text == null ? "" : text.toString(),
                        s.getPostTime(), no.contentIntent));
            }
        } catch (Exception ignored) { }
        out.sort((a, b) -> Long.compare(b.when, a.when));
        items = out;
        count = out.size();
        notifyListener();
    }

    private static void notifyListener() {
        Listener l = listener;
        if (l != null) l.onCount(count);
    }
}
