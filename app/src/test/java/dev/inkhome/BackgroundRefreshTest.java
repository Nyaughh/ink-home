package dev.inkhome;

import android.content.Context;
import android.content.SharedPreferences;
import java.util.HashMap;
import java.util.Map;
import org.json.JSONObject;
import org.junit.Test;

import static org.junit.Assert.*;
import static org.mockito.Mockito.*;

/** The pieces that keep the once-a-minute background refresh cheap. */
public class BackgroundRefreshTest {
    private static final String BOOK = "/storage/emulated/0/Books/One.epub";

    private static Store store(Map<String, Object> values) {
        SharedPreferences prefs = mock(SharedPreferences.class, call -> {
            String key = call.getArgument(0);
            switch (call.getMethod().getName()) {
                case "contains": return values.containsKey(key);
                case "getInt":
                case "getLong":
                case "getBoolean":
                case "getFloat":
                case "getString":
                    return values.getOrDefault(key, call.getArgument(1));
                default: throw new AssertionError(call.getMethod());
            }
        });
        Context context = mock(Context.class);
        when(context.getApplicationContext()).thenReturn(context);
        when(context.getSharedPreferences("inkhome", Context.MODE_PRIVATE)).thenReturn(prefs);
        return new Store(context);
    }

    @Test public void cachedLookupsFollowTheStoredText() throws Exception {
        Map<String, Object> values = new HashMap<>();
        values.put("readpos", "{\"" + BOOK + "\":{\"c\":2,\"o\":10,\"p\":0.25,\"t\":1000}}");
        values.put("opened", "{\"" + BOOK + "\":500}");
        Store store = store(values);

        assertEquals(0.25, store.readerProgress(BOOK)[0], 1e-9);
        assertEquals(2, store.readerPosition(BOOK)[0]);
        assertEquals(500, store.openedAt(BOOK));
        assertNull(store.readerProgress("/other.epub"));

        // A later write replaces the stored text; the next lookup must see it.
        values.put("readpos", "{\"" + BOOK + "\":{\"c\":3,\"o\":0,\"p\":0.5,\"t\":2000}}");
        values.put("opened", "{}");
        assertEquals(0.5, store.readerProgress(BOOK)[0], 1e-9);
        assertEquals(2000, (long) store.readerProgress(BOOK)[1]);
        assertEquals(3, store.readerPosition(BOOK)[0]);
        assertEquals(0, store.openedAt(BOOK));
    }

    @Test public void unreadableStoredTextReadsAsEmpty() {
        Map<String, Object> values = new HashMap<>();
        values.put("finished", "not json");
        assertEquals(-1, store(values).finishedOverride(BOOK));
    }

    @Test public void foldOnlyRaisesTotalsAndReportsWhetherAnythingChanged() throws Exception {
        JSONObject log = new JSONObject("{\"20261210\":40,\"20261211\":5}");
        Map<String, Long> measured = new HashMap<>();
        measured.put("20261210", 10 * 60_000L);   // partial yesterday: must not shrink
        measured.put("20261211", 5 * 60_000L + 30_000L);  // same whole minutes
        assertFalse(Stats.fold(log, measured));
        assertEquals(40, log.getInt("20261210"));
        assertEquals(5, log.getInt("20261211"));

        measured.put("20261211", 7 * 60_000L);
        assertTrue(Stats.fold(log, measured));
        assertEquals(7, log.getInt("20261211"));

        // A day seen for the first time is recorded even at zero minutes, as before.
        measured.clear();
        measured.put("20261212", 20_000L);
        assertTrue(Stats.fold(log, measured));
        assertEquals(0, log.getInt("20261212"));
    }
}
