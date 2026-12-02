package dev.inkhome;

import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.PowerManager;

import java.io.File;

/**
 * Hands a picture to Boox firmware as its sleep screen, the way the firmware's own
 * "Set as screensaver" does: one broadcast to the Onyx system app, which needs no permission.
 * The action and extras are those of Onyx's SDK (ScreenSaverUtils.setScreenResource).
 */
final class OnyxSleep {
    static final String SYSTEM_APP = "com.onyx";
    private static final String ACTION = "onyx.action.SCREENSAVER";
    private static final int TYPE_SLEEP = 16;
    /** The firmware refuses larger pictures. */
    static final long MAX_BYTES = 10L * 1024 * 1024;

    private OnyxSleep() {}

    static boolean present(Context c) {
        try {
            c.getPackageManager().getPackageInfo(SYSTEM_APP, 0);
            return true;
        } catch (PackageManager.NameNotFoundException e) {
            return false;
        }
    }

    static Intent request(File picture) {
        return new Intent(ACTION)
                .putExtra("type", TYPE_SLEEP)
                .putExtra("file", picture.getAbsolutePath())
                .putExtra("show_result_hint", false);
    }

    /**
     * Returns false when nothing was sent. The firmware blanks its sleep screen if a picture
     * arrives while the panel is off, so that case waits for the next update.
     */
    static boolean apply(Context c, File picture) {
        if (!present(c) || !picture.isFile() || picture.length() > MAX_BYTES) return false;
        PowerManager power = c.getSystemService(PowerManager.class);
        if (power != null && !power.isInteractive()) return false;
        c.sendBroadcast(request(picture));
        return true;
    }
}
