package org.triaevum.android;

import android.content.Context;
import android.os.Build;
import android.util.Log;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Enumeration;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;
import java.util.zip.ZipInputStream;

/** Vulkan driver selection shared by the launcher and game processes. */
public final class TurnipDriver {
    private static final String DRIVER = "libturnip.so";
    private static final String PANVK_DRIVER = "libvulkan_panfrost.so";
    private static final String PANVK_PACKAGE = "panvk_faux123_universal_v2.0.0";
    private static final String PANVK_SHA256 = "31fdc15e5a8becd21e813bcd363eec4fcb50efc7f9df957149b696e72a6b15ba";
    private static final String PANVK_TRIAL = "startup-trial-panvk";
    private static final String BUNDLED_DRIVER = "libturnip_bundled.so";
    private static final String BUNDLED_TRIAL = "startup-trial-bundled-26.3.0";
    private static final String MODE = "selection";
    // Keep IMPORTED and the original directory for existing Turnip installations.
    public enum Mode { BUNDLED, IMPORTED, PANVK, PANVK_BUNDLED, SYSTEM }
    public enum Gpu {
        MALI, MALI_BUNDLED, MALI_BUNDLED_MANUAL, ADRENO_6XX, ADRENO, OTHER, UNKNOWN;

        public boolean allows(Mode mode) {
            // A failed probe is different from a known unsupported GPU.
            // Only explicitly imported drivers can be tried without a GPU ID.
            if ((this == UNKNOWN || this == OTHER) &&
                (mode == Mode.SYSTEM || mode == Mode.PANVK || mode == Mode.IMPORTED)) return true;
            switch (mode) {
                case PANVK: return this == MALI || this == MALI_BUNDLED || this == MALI_BUNDLED_MANUAL;
                case PANVK_BUNDLED: return this == MALI_BUNDLED || this == MALI_BUNDLED_MANUAL;
                case IMPORTED: return this == ADRENO || this == ADRENO_6XX;
                case BUNDLED: return this == ADRENO_6XX;
                default: return mode == Mode.SYSTEM;
            }
        }
    }

    private static final String STARTUP_TRIAL = "startup-trial";
    private static File activeTrial;
    private static boolean waitForGameFrame;
    private static String selectedDiagnostic;
    private static final long MAX_BYTES = 128L * 1024 * 1024;

    private TurnipDriver() {}

    private static File directory(Context context) {
        return new File(context.getFilesDir(), "turnip-driver");
    }

    public static boolean available(Context context) {
        return new File(context.getApplicationInfo().nativeLibraryDir, "libtriaevum_vulkan.so").isFile();
    }

    public static boolean imported(Context context) {
        return new File(directory(context), DRIVER).isFile();
    }

    public static boolean panvkImported(Context context) {
        return new File(directory(context), PANVK_DRIVER).isFile();
    }

    public static Gpu systemGpu() {
        try {
            System.loadLibrary("triaevum_vulkan");
            int family = systemGpuFamily();
            if (family == 0) return fallbackGpu(org.triaevum.android.diagnostics.StartupDiagnostics.gpuName());
            if (family == -3) return Gpu.MALI_BUNDLED_MANUAL;
            if (family == -2) return Gpu.MALI_BUNDLED;
            if (family == -1) return Gpu.MALI;
            if (family == 6) return Gpu.ADRENO_6XX;
            return family > 0 ? Gpu.ADRENO : Gpu.OTHER;
        } catch (UnsatisfiedLinkError error) {
            Log.w("TriAevum", "Custom Vulkan loader unavailable", error);
            return Gpu.OTHER;
        }
    }

    static Gpu fallbackGpu(String description) {
        if (description == null) return Gpu.UNKNOWN;
        String renderer = description.toLowerCase(java.util.Locale.ROOT);
        if (renderer.contains("mali") || renderer.contains("immortalis")) return Gpu.MALI;
        if (renderer.contains("adreno")) return Gpu.ADRENO;
        if (renderer.contains("xclipse") || renderer.contains("powervr")) return Gpu.OTHER;
        return Gpu.UNKNOWN;
    }

    public static boolean bundledAvailable(Context context) {
        return new File(context.getApplicationInfo().nativeLibraryDir, BUNDLED_DRIVER).isFile();
    }

    public static Mode mode(Context context, Gpu gpu) {
        Mode configured = readMode(directory(context), imported(context));
        // BUNDLED is the historical default. Keep explicit System and ZIP selections.
        return configured == Mode.BUNDLED ? automaticMode(gpu) : configured;
    }

    static Mode automaticMode(Gpu gpu) {
        if (gpu == Gpu.MALI_BUNDLED) return Mode.PANVK_BUNDLED;
        return gpu.allows(Mode.BUNDLED) ? Mode.BUNDLED : Mode.SYSTEM;
    }

    static Mode readMode(File root, boolean imported) {
        try {
            String configured = new String(Files.readAllBytes(new File(root, MODE).toPath()), StandardCharsets.US_ASCII);
            return Mode.valueOf(configured);
        } catch (IOException | IllegalArgumentException ignored) {
            // Preserve imported drivers selected on installations without a mode file.
            return imported ? Mode.IMPORTED : Mode.BUNDLED;
        }
    }

    public static void setMode(Context context, Mode mode) throws IOException {
        File root = directory(context);
        ensureDirectory(root);
        if (mode != Mode.SYSTEM)
            Files.deleteIfExists(new File(root, trialName(mode)).toPath());
        writeMode(root, mode);
    }

    public static boolean hasUnfinishedTrial(Context context, Mode mode) {
        return mode != Mode.SYSTEM && new File(directory(context), trialName(mode)).isFile();
    }

    private static String trialName(Mode mode) {
        if (mode == Mode.PANVK_BUNDLED) return "startup-trial-" + PANVK_PACKAGE;
        if (mode == Mode.PANVK) return PANVK_TRIAL;
        return mode == Mode.BUNDLED ? BUNDLED_TRIAL : STARTUP_TRIAL;
    }

    private static void writeMode(File root, Mode mode) throws IOException {
        File pending = File.createTempFile("selection-", ".tmp", root);
        try {
            Files.write(pending.toPath(), mode.name().getBytes(StandardCharsets.US_ASCII));
            Files.move(pending.toPath(), new File(root, MODE).toPath(),
                       StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
        } finally {
            Files.deleteIfExists(pending.toPath());
        }
    }

    static boolean beginTrial(File root, Mode mode) throws IOException {
        return new File(root, trialName(mode)).createNewFile();
    }

    // Use the loader result, including trial fallback. A new import can report
    // the same Vulkan version and UUID as the previously installed library.
    static String warmupSource(Context context, String result) {
        return warmupSource(directory(context), result);
    }

    static String warmupSource(File root, String result) {
        if (!result.endsWith("_selected")) return "system";
        if (!result.endsWith("_imported_selected")) return result;
        File library = new File(root, result.startsWith("panvk_") ? PANVK_DRIVER : DRIVER);
        return result + "/" + library.length() + "/" + library.lastModified();
    }

    public static synchronized String select(Context context) {
        if (selectedDiagnostic != null) return selectedDiagnostic;
        if (!available(context)) return "system_vulkan";
        File root = directory(context);
        Gpu gpu = systemGpu();
        Mode mode = mode(context, gpu);
        if (mode == Mode.SYSTEM ||
            (mode == Mode.IMPORTED && !imported(context)) ||
            (mode == Mode.PANVK && !panvkImported(context)) ||
            (mode == Mode.BUNDLED && !bundledAvailable(context))) return "system_vulkan";
        if (!gpu.allows(mode)) return "system_vulkan";
        boolean panvk = mode == Mode.PANVK || mode == Mode.PANVK_BUNDLED;
        String kind = panvk ? "panvk" : "turnip";
        try {
            ensureDirectory(root);
            File trial = new File(root, trialName(mode));
            if (!beginTrial(root, mode)) {
                Log.w("TriAevum", "Previous " + kind + " startup did not reach presentation; using system Vulkan");
                return kind + "_previous_startup_incomplete_using_system";
            }
            String nativeDir = context.getApplicationInfo().nativeLibraryDir;
            boolean bundled = mode == Mode.BUNDLED || mode == Mode.PANVK_BUNDLED;
            String driverDir = mode == Mode.BUNDLED ? nativeDir : root.getAbsolutePath();
            if (mode == Mode.PANVK_BUNDLED)
                driverDir = prepareBundledPanvk(context).getAbsolutePath();
            if (selectNative(nativeDir, driverDir, bundled, panvk)) {
                activeTrial = trial;
                waitForGameFrame = panvk;
                selectedDiagnostic = !bundled ? kind + "_imported_selected" :
                    (panvk ? "panvk_bundled_2.0.0_selected" : "turnip_bundled_26.3.0_selected");
                return selectedDiagnostic;
            }
        } catch (IOException | UnsatisfiedLinkError error) {
            Log.w("TriAevum", "Custom Vulkan loader unavailable", error);
        }
        return kind + "_unavailable_using_system";
    }

    public static synchronized void framePresented(boolean gameFrame) {
        if (activeTrial != null && (!waitForGameFrame || gameFrame)) {
            if (!activeTrial.delete() && activeTrial.exists())
                Log.w("TriAevum", "Could not clear the Vulkan driver startup trial");
            activeTrial = null;
        }
    }

    private static native boolean selectNative(String nativeDir, String driverDir, boolean bundled, boolean panvk);
    private static native int systemGpuFamily();

    public static final class IncompatibleGpuException extends IOException {
        IncompatibleGpuException(Gpu gpu, Mode mode) {
            super("Driver " + mode + " does not match GPU " + gpu);
        }
    }

    public static Mode importZip(Context context, InputStream source) throws IOException, JSONException {
        if (!available(context)) throw new IOException("Custom Vulkan loader unavailable");
        return importZip(directory(context), source, systemGpu(), Build.VERSION.SDK_INT);
    }

    private static void ensureDirectory(File root) throws IOException {
        if (!root.isDirectory() && !root.mkdirs() && !root.isDirectory()) {
            throw new IOException("Cannot create the private driver directory");
        }
    }

    static Mode importZip(File root, InputStream source, Gpu gpu, int sdk) throws IOException, JSONException {
        ensureDirectory(root);
        File archive = File.createTempFile("package-", ".zip", root);
        try {
            try (OutputStream output = new FileOutputStream(archive)) {
                copyLimited(source, output, MAX_BYTES);
            }
            try (ZipFile zip = new ZipFile(archive)) {
                ZipEntry entry = findLibrary(zip, sdk);
                String path = entry.getName();
                boolean panvk = path.substring(path.lastIndexOf('/') + 1).equals(PANVK_DRIVER);
                Mode mode = panvk ? Mode.PANVK : Mode.IMPORTED;
                if (!gpu.allows(mode)) throw new IncompatibleGpuException(gpu, mode);
                if ((gpu == Gpu.UNKNOWN || gpu == Gpu.OTHER) && !panvk) {
                    String name = path.substring(path.lastIndexOf('/') + 1);
                    if (!name.equals("libvulkan_freedreno.so") && !name.equals("vulkan.adreno.so") && !name.equals(DRIVER))
                        throw new IOException("Cannot identify the Vulkan driver on an unknown GPU");
                }
                try (InputStream library = zip.getInputStream(entry)) {
                    install(root, library, panvk ? PANVK_DRIVER : DRIVER);
                }
                // Only re-arm the imported driver, preserving other failed trials.
                Files.deleteIfExists(new File(root, trialName(mode)).toPath());
                writeMode(root, mode);
                return mode;
            }
        } finally {
            Files.deleteIfExists(archive.toPath());
        }
    }

    private static ZipEntry findLibrary(ZipFile zip, int sdk) throws IOException, JSONException {
        if (zip.size() > 256) throw new IOException("Too many files in driver ZIP");
        ZipEntry metadata = null;
        ZipEntry singleLibrary = null;
        int libraries = 0;
        for (Enumeration<? extends ZipEntry> entries = zip.entries(); entries.hasMoreElements();) {
            ZipEntry entry = entries.nextElement();
            String name = entry.getName();
            if (entry.isDirectory()) continue;
            if (name.equals("meta.json") || name.endsWith("/meta.json")) {
                if (metadata != null) throw new IOException("Ambiguous driver metadata");
                metadata = entry;
            } else if (name.endsWith(".so")) {
                singleLibrary = entry;
                libraries++;
            }
        }
        if (metadata == null) {
            if (libraries == 1) return singleLibrary;
            throw new IOException("Expected one .so or meta.json with libraryName");
        }
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (InputStream input = zip.getInputStream(metadata)) {
            copyLimited(input, bytes, 64 * 1024);
        }
        JSONObject meta = new JSONObject(new String(bytes.toByteArray(), StandardCharsets.UTF_8));
        if (meta.has("minApi") && meta.getInt("minApi") > sdk)
            throw new IOException("Driver requires a newer Android version");
        String name = meta.getString("libraryName");
        if (!name.matches("[A-Za-z0-9_.+-]+\\.so")) throw new IOException("Invalid Vulkan library name");
        String path = metadata.getName();
        String wanted = path.substring(0, path.lastIndexOf('/') + 1) + name;
        ZipEntry library = null;
        for (Enumeration<? extends ZipEntry> entries = zip.entries(); entries.hasMoreElements();) {
            ZipEntry entry = entries.nextElement();
            if (!entry.isDirectory() && entry.getName().equals(wanted)) {
                if (library != null) throw new IOException("Duplicate Vulkan library");
                library = entry;
            }
        }
        if (library == null) throw new IOException("Vulkan library missing from driver ZIP");
        return library;
    }

    // The signed APK carries the pinned ZIP. Never replace an imported HAL or its selection.
    private static File prepareBundledPanvk(Context context) throws IOException {
        File root = new File(context.getCodeCacheDir(), PANVK_PACKAGE);
        ensureDirectory(root);
        File library = new File(root, PANVK_DRIVER);
        if (library.isFile() && matchesBundledPanvk(library)) return root;
        try (InputStream asset = context.getAssets().open("drivers/" + PANVK_PACKAGE + ".adpkg.zip")) {
            extractBundledPanvk(root, asset);
        }
        if (!matchesBundledPanvk(library)) throw new IOException("Incorrect bundled PanVK SHA-256");
        return root;
    }

    private static boolean matchesBundledPanvk(File library) throws IOException {
        try (InputStream file = Files.newInputStream(library.toPath())) {
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            byte[] buffer = new byte[64 * 1024];
            for (int n; (n = file.read(buffer)) != -1;) digest.update(buffer, 0, n);
            StringBuilder hex = new StringBuilder(64);
            for (byte b : digest.digest()) {
                hex.append(Character.forDigit((b & 0xff) >> 4, 16));
                hex.append(Character.forDigit(b & 15, 16));
            }
            return PANVK_SHA256.contentEquals(hex);
        } catch (NoSuchAlgorithmException e) {
            throw new IOException("Cannot verify PanVK", e);
        }
    }

    static void extractBundledPanvk(File root, InputStream asset) throws IOException {
        try (ZipInputStream zip = new ZipInputStream(asset)) {
            for (ZipEntry entry; (entry = zip.getNextEntry()) != null;) {
                if (PANVK_DRIVER.equals(entry.getName())) {
                    install(root, zip, PANVK_DRIVER);
                    return;
                }
            }
        }
        throw new IOException("Missing bundled PanVK HAL");
    }

    private static void install(File root, InputStream library, String target) throws IOException {
        File temporary = File.createTempFile("driver-", ".tmp", root);
        try {
            DataInputStream input = new DataInputStream(library);
            try (FileOutputStream output = new FileOutputStream(temporary)) {
                // Keep the loadable file read-only starting before the first write.
                if (!temporary.setReadOnly()) throw new IOException("Cannot protect Vulkan driver file");
                byte[] header = new byte[64];
                input.readFully(header);
                if (header[0] != 0x7f || header[1] != 'E' || header[2] != 'L' || header[3] != 'F' ||
                    header[4] != 2 || header[5] != 1 || header[16] != 3 || header[17] != 0 ||
                    (header[18] & 0xff) != 183 || header[19] != 0) {
                    throw new IOException("Expected an ARM64 ELF shared library");
                }
                output.write(header);
                copyLimited(input, output, MAX_BYTES - header.length);
                output.getFD().sync();
            }
            // A malformed replacement cannot change the previously installed driver.
            Files.move(temporary.toPath(), new File(root, target).toPath(),
                StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
        } finally {
            Files.deleteIfExists(temporary.toPath());
        }
    }

    private static void copyLimited(InputStream input, OutputStream output, long remaining) throws IOException {
        byte[] buffer = new byte[64 * 1024];
        for (int count; (count = input.read(buffer)) != -1;) {
            remaining -= count;
            if (remaining < 0) throw new IOException("Driver ZIP exceeds size limit");
            output.write(buffer, 0, count);
        }
    }
}
