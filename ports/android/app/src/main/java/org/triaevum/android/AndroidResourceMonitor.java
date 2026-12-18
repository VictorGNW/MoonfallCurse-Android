package org.triaevum.android;

import android.content.ComponentCallbacks2;
import android.content.Context;
import android.os.PowerManager;
import android.util.Log;

/** Optional Android 10+ signals. The renderer consumes hints at frame boundaries. */
final class AndroidResourceMonitor {
    private static native void setThermalLimited(boolean limited);
    private static native void requestTrim();

    private PowerManager manager;
    private PowerManager.OnThermalStatusChangedListener listener;

    void start(Context context) {
        if (listener != null) return;
        try {
            manager = context.getSystemService(PowerManager.class);
            if (manager == null) return;
            listener = new PowerManager.OnThermalStatusChangedListener() {
                @Override public void onThermalStatusChanged(int status) {
                    if (listener != this) return; // A callback queued before pause.
                    try {
                        setThermalLimited(status >= PowerManager.THERMAL_STATUS_SEVERE);
                    } catch (UnsatisfiedLinkError ignored) {
                        // The native game library may be unavailable during startup.
                    }
                }
            };
            manager.addThermalStatusListener(context.getMainExecutor(), listener);
        } catch (RuntimeException unavailable) {
            listener = null;
            manager = null;
            Log.w("TriAevum", "Thermal notifications unavailable");
        }
    }

    void stop() {
        PowerManager.OnThermalStatusChangedListener previous = listener;
        listener = null;
        try {
            if (previous != null) manager.removeThermalStatusListener(previous);
        } catch (RuntimeException unavailable) {
            Log.w("TriAevum", "Thermal listener removal failed");
        } finally {
            manager = null;
        }
        try {
            setThermalLimited(false);
        } catch (UnsatisfiedLinkError ignored) {
            // SDL may already have unloaded the library.
        }
    }

    @SuppressWarnings("deprecation")
    static void trim(int level) {
        // A hidden window alone is not a low-memory notification.
        if (level != ComponentCallbacks2.TRIM_MEMORY_RUNNING_LOW &&
            level != ComponentCallbacks2.TRIM_MEMORY_RUNNING_CRITICAL &&
            level < ComponentCallbacks2.TRIM_MEMORY_MODERATE) return;
        try {
            requestTrim();
        } catch (UnsatisfiedLinkError ignored) {
            // No native resources to retire.
        }
    }
}
