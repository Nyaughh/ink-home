package dev.inkhome;

import static org.junit.Assert.*;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.LinkedHashMap;
import java.util.Map;
import org.json.JSONObject;
import org.junit.Test;

public class LayoutPresetsTest {
    private static String asset(String name) throws Exception {
        File file = new File("src/main/assets/layouts/" + name);
        if (!file.exists()) file = new File("app/src/main/assets/layouts/" + name);
        return new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8);
    }

    @Test public void builtInLayoutsLoadWithNothingSkipped() throws Exception {
        for (String name : new String[]{"bento-two-pages.json"}) {
            LayoutPresets.Preset preset = LayoutPresets.parse(asset(name));
            assertTrue(name + " skipped " + preset.skipped, preset.skipped.isEmpty());
            assertFalse(preset.name.isEmpty());
            for (HomeLayout.Item item : preset.layout.items)
                assertTrue(name + " " + item.type, preset.layout.fits(item, item.x, item.y, item.w, item.h));
        }
        LayoutPresets.Preset two = LayoutPresets.parse(asset("bento-two-pages.json"));
        assertEquals("Bento", two.name);
        assertEquals(2, two.layout.pages);
        assertEquals(9, two.layout.on(0).size());
        assertEquals(6, two.layout.on(1).size());
        assertEquals("small", two.look.get("gap"));
        assertEquals("menu", two.look.get("dock"));
        assertEquals("true", two.look.get("topBarTime"));
        assertEquals("bottom", LayoutPresets.readingLook().get("dock"));
        assertEquals("false", LayoutPresets.readingLook().get("borders"));
    }

    @Test public void exportRoundTripsAndKeepsPrivateThingsOut() throws Exception {
        HomeLayout layout = new HomeLayout();
        layout.addPage();
        HomeLayout.Item habit = new HomeLayout.Item("habit", "grid", 0, 0, 2, 4);
        habit.page = 1;
        habit.settings.put("name", "Study");
        habit.settings.put("marks", "20000,20001");
        habit.settings.put("start", "20000");
        layout.items.add(habit);
        HomeLayout.Item photo = new HomeLayout.Item("photo", "fit", 2, 0, 2, 4);
        photo.settings.put("source", "/sdcard/Pictures/me.jpg");
        layout.items.add(photo);
        Map<String, String> look = new LinkedHashMap<>();
        look.put("gap", "large");
        look.put("borders", "true");
        String text = LayoutPresets.export(layout, "Mine", look);
        assertFalse(text.contains("20001"));
        assertFalse(text.contains("me.jpg"));
        assertEquals(2, new JSONObject(text).getJSONArray("widgets").getJSONObject(0).getInt("page"));

        LayoutPresets.Preset back = LayoutPresets.parse(text);
        assertEquals("Mine", back.name);
        assertEquals(2, back.layout.pages);
        assertEquals(2, back.layout.items.size());
        HomeLayout.Item study = back.layout.items.get(0);
        assertEquals(1, study.page);
        assertEquals("Study", study.settings.get("name"));
        assertNull(study.settings.get("marks"));
        assertEquals("fit", back.layout.items.get(1).variant);
        assertEquals("large", back.look.get("gap"));
        assertEquals("true", back.look.get("borders"));
    }

    @Test public void badWidgetsAreSkippedWithAReason() throws Exception {
        String text = """
                {"inkHomeLayout":1,"name":"x","grid":{"columns":4,"rows":16,"pages":1},
                 "widgets":[
                   {"type":"clock","style":"default","page":1,"x":0,"y":0,"w":4,"h":3},
                   {"type":"clock","style":"default","page":1,"x":0,"y":1,"w":2,"h":2},
                   {"type":"nope","page":1,"x":0,"y":5,"w":1,"h":1},
                   {"type":"current","page":1,"x":0,"y":8,"w":1,"h":1},
                   {"type":"clock","page":3,"x":0,"y":8,"w":1,"h":1},
                   {"type":"clock","style":"weird","page":1,"x":0,"y":12,"w":5,"h":1}
                 ]}""";
        LayoutPresets.Preset preset = LayoutPresets.parse(text);
        assertEquals(1, preset.layout.items.size());
        assertEquals(5, preset.skipped.size());
    }

    @Test(expected = org.json.JSONException.class)
    public void otherFilesAreRefused() throws Exception {
        LayoutPresets.parse("{\"hello\":1}");
    }

    @Test public void favoriteAppsSupportsListStyleAndIconOption() throws Exception {
        assertTrue(java.util.Arrays.asList(FavoriteAppsTile.COMPONENT.variants()).contains("list"));
        String[] iconOptions = FavoriteAppsTile.COMPONENT.options().get(FavoriteAppsTile.ICONS);
        assertArrayEquals(new String[]{"default", "false", "true"}, iconOptions);

        HomeLayout layout = new HomeLayout();
        HomeLayout.Item apps = new HomeLayout.Item("apps", "list", 0, 0, 2, 6);
        apps.settings.put(FavoriteAppsTile.ICONS, "false");
        apps.settings.put("count", "6");
        layout.items.add(apps);

        String exported = LayoutPresets.export(layout, "AppsList", Map.of());
        LayoutPresets.Preset back = LayoutPresets.parse(exported);
        assertTrue(back.skipped.isEmpty());
        HomeLayout.Item parsed = back.layout.items.get(0);
        assertEquals("list", parsed.variant);
        assertEquals("false", parsed.settings.get(FavoriteAppsTile.ICONS));
        assertEquals("6", parsed.settings.get("count"));

        MainActivity host = org.mockito.Mockito.mock(MainActivity.class);
        android.content.SharedPreferences prefs = org.mockito.Mockito.mock(android.content.SharedPreferences.class);
        org.mockito.Mockito.when(prefs.getBoolean("appIcons", true)).thenReturn(true);
        android.content.Context context = org.mockito.Mockito.mock(android.content.Context.class);
        org.mockito.Mockito.when(context.getApplicationContext()).thenReturn(context);
        org.mockito.Mockito.when(context.getSharedPreferences("inkhome", android.content.Context.MODE_PRIVATE)).thenReturn(prefs);
        host.store = new Store(context);

        assertFalse(FavoriteAppsTile.showIcons(host, parsed));
        parsed.settings.put(FavoriteAppsTile.ICONS, "true");
        assertTrue(FavoriteAppsTile.showIcons(host, parsed));
        parsed.settings.remove(FavoriteAppsTile.ICONS);
        assertTrue(FavoriteAppsTile.showIcons(host, parsed));
    }
}
