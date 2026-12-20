package org.triaevum.android;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertThrows;
import static org.junit.Assert.assertTrue;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

import org.triaevum.android.TurnipDriver.Gpu;
import org.triaevum.android.TurnipDriver.Mode;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;

@RunWith(RobolectricTestRunner.class)
@Config(sdk = 29, manifest = Config.NONE)
public class TurnipDriverTest {
    @Rule public TemporaryFolder temporary = new TemporaryFolder();

    @Test public void warmupTracksLoadedDriverAndReplacementEvenOnFallback() throws Exception {
        java.io.File root = temporary.newFolder();
        String system = TurnipDriver.warmupSource(root, "system_vulkan");
        assertEquals(system, TurnipDriver.warmupSource(root, "turnip_unavailable_using_system"));
        assertEquals(system, TurnipDriver.warmupSource(root, "panvk_previous_startup_incomplete_using_system"));
        String bundled = TurnipDriver.warmupSource(root, "panvk_bundled_2.0.0_selected");
        assertFalse(system.equals(bundled));
        Path library = root.toPath().resolve("libvulkan_panfrost.so");
        Files.write(library, arm64Library());
        String imported = TurnipDriver.warmupSource(root, "panvk_imported_selected");
        assertFalse(bundled.equals(imported));
        assertEquals(imported, TurnipDriver.warmupSource(root, "panvk_imported_selected"));
        Files.setLastModifiedTime(library, java.nio.file.attribute.FileTime.fromMillis(100000L));
        assertFalse(imported.equals(TurnipDriver.warmupSource(root, "panvk_imported_selected")));
        assertFalse(imported.equals(TurnipDriver.warmupSource(root, "turnip_imported_selected")));
    }

    @Test public void replacesTheDriverOnlyAfterSuccessfulValidation() throws Exception {
        Path folder = temporary.newFolder().toPath();
        byte[] driver = arm64Library();
        importPackage(folder, Map.of("driver/vulkan.adreno.so", driver));
        assertArrayEquals(driver, installedDriver(folder));

        byte[] invalid = driver.clone();
        invalid[18] = 62; // x86-64
        assertThrows(IOException.class, () -> importPackage(folder, Map.of("vulkan.so", invalid)));
        assertArrayEquals(driver, installedDriver(folder));

        driver[64] = 1;
        importPackage(folder, Map.of("replacement.so", driver));
        assertArrayEquals(driver, installedDriver(folder));
    }

    @Test public void rejectsAmbiguousPackagesWithoutInstallingAnything() throws Exception {
        Path folder = temporary.newFolder().toPath();
        assertThrows(IOException.class, () -> importPackage(folder,
            Map.of("vulkan1.so", arm64Library(), "vulkan2.so", arm64Library())));
        assertFalse(Files.exists(folder.resolve("libturnip.so")));
    }

    @Test public void usesTheLibraryNamedByThePackageMetadata() throws Exception {
        Path folder = temporary.newFolder().toPath();
        byte[] driver = arm64Library();
        importPackage(folder, Map.of(
            "turnip/meta.json", "{\"libraryName\":\"vulkan.adreno.so\"}".getBytes(StandardCharsets.UTF_8),
            "turnip/vulkan.adreno.so", driver,
            "turnip/other.so", new byte[0]));
        assertArrayEquals(driver, installedDriver(folder));
    }

    @Test public void interruptedStartupBlocksAnotherTrialUntilReimport() throws Exception {
        Path folder = temporary.newFolder().toPath();
        importPackage(folder, Map.of("vulkan.so", arm64Library()));
        assertTrue(TurnipDriver.beginTrial(folder.toFile(), TurnipDriver.Mode.IMPORTED));
        assertFalse(TurnipDriver.beginTrial(folder.toFile(), TurnipDriver.Mode.IMPORTED));
        assertThrows(IOException.class, () -> importPackage(folder, Map.of("broken.so", new byte[0])));
        assertFalse(TurnipDriver.beginTrial(folder.toFile(), TurnipDriver.Mode.IMPORTED));
        importPackage(folder, Map.of("replacement.so", arm64Library()));
        assertTrue(TurnipDriver.beginTrial(folder.toFile(), TurnipDriver.Mode.IMPORTED));
    }

    @Test public void defaultsToBundledAndKeepsImportedAndBundledRecoverySeparate() throws Exception {
        Path folder = temporary.newFolder().toPath();
        org.junit.Assert.assertEquals(TurnipDriver.Mode.BUNDLED, TurnipDriver.readMode(folder.toFile(), false));
        assertTrue(TurnipDriver.beginTrial(folder.toFile(), TurnipDriver.Mode.BUNDLED));
        importPackage(folder, Map.of("vulkan.so", arm64Library()));
        org.junit.Assert.assertEquals(TurnipDriver.Mode.IMPORTED, TurnipDriver.readMode(folder.toFile(), true));
        assertTrue(TurnipDriver.beginTrial(folder.toFile(), TurnipDriver.Mode.IMPORTED));
        assertFalse(TurnipDriver.beginTrial(folder.toFile(), TurnipDriver.Mode.BUNDLED));
    }

    @Test public void importsFaux123LayoutOnlyOnMaliAndKeepsTrialsSeparate() throws Exception {
        Path folder = temporary.newFolder().toPath();
        byte[] driver = arm64Library();
        importPackage(folder, Map.of("vulkan.so", driver));
        assertTrue(TurnipDriver.beginTrial(folder.toFile(), Mode.IMPORTED));
        byte[] panvk = arm64Library();
        panvk[64] = 42;
        var contents = Map.of("meta.json",
            "{\"schemaVersion\":1,\"minApi\":29,\"libraryName\":\"libvulkan_panfrost.so\"}".getBytes(StandardCharsets.UTF_8),
            "libvulkan_panfrost.so", panvk);
        assertThrows(IOException.class, () -> importPackage(folder, contents, Gpu.ADRENO_6XX));
        assertThrows(IOException.class, () -> importPackage(folder, contents, Gpu.OTHER));
        assertEquals(Mode.IMPORTED, TurnipDriver.readMode(folder.toFile(), true));
        assertEquals(Mode.PANVK, importPackage(folder, contents, Gpu.MALI));
        assertEquals(Mode.PANVK, TurnipDriver.readMode(folder.toFile(), true));
        assertArrayEquals(panvk, Files.readAllBytes(folder.resolve("libvulkan_panfrost.so")));
        assertArrayEquals(driver, installedDriver(folder));
        assertTrue(TurnipDriver.beginTrial(folder.toFile(), Mode.PANVK));
        assertFalse(TurnipDriver.beginTrial(folder.toFile(), Mode.PANVK));
        assertThrows(IOException.class, () -> importPackage(folder, Map.of("libturnip.so", driver), Gpu.MALI));
        assertFalse(TurnipDriver.beginTrial(folder.toFile(), Mode.PANVK));
        importPackage(folder, contents, Gpu.MALI);
        assertTrue(TurnipDriver.beginTrial(folder.toFile(), Mode.PANVK));
        assertFalse(TurnipDriver.beginTrial(folder.toFile(), Mode.IMPORTED));
    }

    @Test public void rejectsUnsupportedOrBrokenPanvkBeforeReplacement() throws Exception {
        Path folder = temporary.newFolder().toPath();
        byte[] driver = arm64Library();
        importPackage(folder, Map.of("libvulkan_panfrost.so", driver), Gpu.MALI);
        var future = Map.of("meta.json",
            "{\"minApi\":30,\"libraryName\":\"libvulkan_panfrost.so\"}".getBytes(StandardCharsets.UTF_8),
            "libvulkan_panfrost.so", driver);
        assertThrows(IOException.class, () -> importPackage(folder, future, Gpu.MALI));
        assertThrows(IOException.class, () -> importPackage(folder,
            Map.of("libvulkan_panfrost.so", new byte[0]), Gpu.MALI));
        assertArrayEquals(driver, Files.readAllBytes(folder.resolve("libvulkan_panfrost.so")));
        assertEquals(Mode.PANVK, TurnipDriver.readMode(folder.toFile(), false));
    }

    @Test public void selectsOnlyTheEligibleBundledDriver() {
        assertEquals(Mode.PANVK_BUNDLED, TurnipDriver.automaticMode(Gpu.MALI_BUNDLED));
        assertEquals(Mode.BUNDLED, TurnipDriver.automaticMode(Gpu.ADRENO_6XX));
        for (Gpu gpu : new Gpu[]{Gpu.MALI, Gpu.MALI_BUNDLED_MANUAL, Gpu.ADRENO, Gpu.OTHER})
            assertEquals(Mode.SYSTEM, TurnipDriver.automaticMode(gpu));
        for (Gpu gpu : Gpu.values())
            assertEquals(gpu == Gpu.MALI_BUNDLED || gpu == Gpu.MALI_BUNDLED_MANUAL, gpu.allows(Mode.PANVK_BUNDLED));
        assertTrue(Gpu.MALI_BUNDLED_MANUAL.allows(Mode.PANVK));
        assertTrue(Gpu.MALI_BUNDLED_MANUAL.allows(Mode.SYSTEM));
        assertFalse(Gpu.MALI_BUNDLED_MANUAL.allows(Mode.IMPORTED));
        assertFalse(Gpu.MALI_BUNDLED_MANUAL.allows(Mode.BUNDLED));
        assertTrue(Gpu.MALI_BUNDLED.allows(Mode.PANVK));
        assertFalse(Gpu.MALI_BUNDLED.allows(Mode.IMPORTED));
        assertFalse(Gpu.MALI_BUNDLED.allows(Mode.BUNDLED));
        assertTrue(Gpu.ADRENO_6XX.allows(Mode.BUNDLED));
        assertFalse(Gpu.ADRENO.allows(Mode.BUNDLED));
        assertTrue(Gpu.ADRENO.allows(Mode.IMPORTED));
        assertFalse(Gpu.MALI.allows(Mode.BUNDLED));
        assertFalse(Gpu.MALI.allows(Mode.IMPORTED));
        assertTrue(Gpu.MALI.allows(Mode.PANVK));
        assertFalse(Gpu.OTHER.allows(Mode.PANVK));
        assertTrue(Gpu.OTHER.allows(Mode.SYSTEM));
    }

    @Test public void bundledPanvkPreservesManualSelectionAndHasIndependentRecovery() throws Exception {
        Path root = temporary.newFolder().toPath();
        Path cache = temporary.newFolder().toPath();
        String hal = "libvulkan_panfrost.so";
        byte[] imported = arm64Library();
        importPackage(root, Map.of(hal, imported), Gpu.MALI_BUNDLED);
        assertTrue(TurnipDriver.beginTrial(root.toFile(), Mode.PANVK));
        assertTrue(TurnipDriver.beginTrial(root.toFile(), Mode.PANVK_BUNDLED));
        assertTrue(TurnipDriver.beginTrial(root.toFile(), Mode.BUNDLED));
        byte[] bundled = arm64Library();
        bundled[64] = 99;
        TurnipDriver.extractBundledPanvk(cache.toFile(), archive(Map.of(hal, bundled)));
        assertArrayEquals(bundled, Files.readAllBytes(cache.resolve(hal)));
        assertArrayEquals(imported, Files.readAllBytes(root.resolve(hal)));
        assertEquals(Mode.PANVK, TurnipDriver.readMode(root.toFile(), false));
        assertFalse(TurnipDriver.beginTrial(root.toFile(), Mode.PANVK_BUNDLED));
        assertFalse(TurnipDriver.beginTrial(root.toFile(), Mode.PANVK));
        assertThrows(IOException.class, () ->
            TurnipDriver.extractBundledPanvk(cache.toFile(), archive(Map.of("libturnip.so", bundled))));
        assertThrows(IOException.class, () ->
            TurnipDriver.extractBundledPanvk(cache.toFile(), archive(Map.of(hal, new byte[0]))));
        assertArrayEquals(bundled, Files.readAllBytes(cache.resolve(hal)));
    }

    private static byte[] installedDriver(Path folder) throws IOException {
        return Files.readAllBytes(folder.resolve("libturnip.so"));
    }

    private static byte[] arm64Library() {
        byte[] driver = new byte[65];
        driver[0] = 0x7f;
        driver[1] = 'E';
        driver[2] = 'L';
        driver[3] = 'F';
        driver[4] = 2;
        driver[5] = 1;
        driver[16] = 3;
        driver[18] = (byte) 183;
        return driver;
    }

    private static void importPackage(Path folder, Map<String, byte[]> entries) throws Exception {
        importPackage(folder, entries, Gpu.ADRENO);
    }

    private static Mode importPackage(Path folder, Map<String, byte[]> entries, Gpu gpu) throws Exception {
        return TurnipDriver.importZip(folder.toFile(), archive(entries), gpu, 29);
    }

    private static ByteArrayInputStream archive(Map<String, byte[]> entries) throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (ZipOutputStream zip = new ZipOutputStream(bytes)) {
            for (Map.Entry<String, byte[]> entry : entries.entrySet()) {
                zip.putNextEntry(new ZipEntry(entry.getKey()));
                zip.write(entry.getValue());
                zip.closeEntry();
            }
        }
        return new ByteArrayInputStream(bytes.toByteArray());
    }
}
