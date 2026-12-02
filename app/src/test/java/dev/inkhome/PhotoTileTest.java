package dev.inkhome;

import static org.junit.Assert.*;

import java.io.File;
import java.nio.file.Files;
import java.util.TimeZone;
import org.junit.Test;

public class PhotoTileTest {
    private static File folderWith(String... names) throws Exception {
        File dir = Files.createTempDirectory("photos").toFile();
        for (String name : names) assertTrue(new File(dir, name).createNewFile());
        return dir;
    }

    @Test public void aSinglePictureAlwaysShows() throws Exception {
        File dir = folderWith("one.jpg");
        File picture = new File(dir, "one.jpg");
        assertEquals(picture, PhotoTile.current(picture.getAbsolutePath(), "daily", 0));
        assertEquals(picture, PhotoTile.current(picture.getAbsolutePath(), "hourly", 123_456_789L));
    }

    @Test public void aFolderRotatesThroughItsPicturesByName() throws Exception {
        File dir = folderWith("b.png", "a.jpg", "notes.txt", ".hidden.jpg", "c.webp");
        assertEquals(3, PhotoTile.folder(dir).size());
        assertEquals("a.jpg", PhotoTile.folder(dir).get(0).getName());
        TimeZone zone = TimeZone.getDefault();
        try {
            TimeZone.setDefault(TimeZone.getTimeZone("UTC"));
            long day = 86_400_000L;
            String first = PhotoTile.current(dir.getAbsolutePath(), "daily", 0).getName();
            String second = PhotoTile.current(dir.getAbsolutePath(), "daily", day).getName();
            String fourth = PhotoTile.current(dir.getAbsolutePath(), "daily", 3 * day).getName();
            assertNotEquals(first, second);
            // Three pictures: the fourth day comes back to the first picture.
            assertEquals(first, fourth);
            // The same picture holds all day, and hourly changes within it.
            assertEquals(first, PhotoTile.current(dir.getAbsolutePath(), "daily", day - 1).getName());
            assertNotEquals(PhotoTile.current(dir.getAbsolutePath(), "hourly", 0).getName(),
                    PhotoTile.current(dir.getAbsolutePath(), "hourly", 3_600_000L).getName());
        } finally {
            TimeZone.setDefault(zone);
        }
    }

    @Test public void missingOrEmptySourcesShowNothing() throws Exception {
        assertNull(PhotoTile.current(null, "daily", 0));
        assertNull(PhotoTile.current("", "daily", 0));
        assertNull(PhotoTile.current("/no/such/place.jpg", "daily", 0));
        assertNull(PhotoTile.current(folderWith("readme.txt").getAbsolutePath(), "daily", 0));
    }
}
