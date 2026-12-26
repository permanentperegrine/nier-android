package io.github.nierrecomp;

import android.content.ContentResolver;
import android.content.Context;
import android.database.ContentObserver;
import android.database.Cursor;
import android.net.Uri;
import android.os.Handler;
import android.provider.Settings;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;
import java.util.TreeMap;
import java.util.regex.Pattern;

/**
 * The device's own performance and fan modes, for the log: at the start, when one changes and with each mark. Android has
 * no interface for them. Handhelds keep them among the system's settings (AYN's as "performance_mode" and "fan_mode", not
 * confirmed on the Thor), so every setting with a name like these is taken, with its value as the device has it. Of any
 * other that changes during play only the name is logged, once: that finds a mode kept under a name not thought of here.
 */
final class DeviceMode extends ContentObserver {
    private static final String[] KNOWN = {"performance_mode", "fan_mode"};
    private static final Pattern NAME = Pattern.compile("perf|(^|_)fan(_|$)|power_?mode|low_power$|thermal|cooling|turbo");
    private static final Pattern VALUE = Pattern.compile("[\\w.-]{1,16}");  // a mode, not a list of apps

    private static Map<String, String> last;  // kept while the game is in the background: that may be when it changes
    private static final Set<String> others = new HashSet<>();

    private final ContentResolver resolver;

    DeviceMode(Context c, Handler handler) {
        super(handler);
        resolver = c.getContentResolver();
    }

    void start() {
        read();
        try {
            resolver.registerContentObserver(Settings.System.CONTENT_URI, true, this);
            resolver.registerContentObserver(Settings.Global.CONTENT_URI, true, this);
        } catch (RuntimeException e) {
            Live.log("device: its settings cannot be watched: " + e);
        }
    }

    void stop() { resolver.unregisterContentObserver(this); }

    @Override
    public void onChange(boolean self, Uri uri) {
        String name = uri == null ? null : uri.getLastPathSegment();
        if (name != null && !NAME.matcher(name).find()) {
            if (others.add(name)) Live.log("device: its setting \"" + name + "\" changed, frame " + Live.frames());
            return;
        }
        read();
    }

    void read() {
        Map<String, String> now = new TreeMap<>();
        all(Settings.System.CONTENT_URI, now);
        all(Settings.Global.CONTENT_URI, now);
        for (String name : KNOWN) {
            try {
                keep(name, Settings.System.getString(resolver, name), now);
            } catch (RuntimeException e) {  // Android keeps some from apps
                if (last(null) == null) Live.log("device: " + name + " cannot be read: " + e.getMessage());
            }
        }
        Map<String, String> before = last(now);
        if (before == null) {
            Live.log("device: " + text());
            return;
        }
        Set<String> names = new java.util.TreeSet<>(before.keySet());
        names.addAll(now.keySet());
        for (String name : names) {
            String from = before.get(name), to = now.get(name);
            if (!java.util.Objects.equals(from, to))
                Live.log(LogMarks.SETTING + "the device's " + name + " " + from + " -> " + to + ", frame " + Live.frames());
        }
    }

    // The last ones, and with `next` those from now on.
    private static synchronized Map<String, String> last(Map<String, String> next) {
        Map<String, String> was = last;
        if (next != null) last = next;
        return was;
    }

    /** "performance_mode=1 ..." */
    static String text() {
        Map<String, String> now = last(null);
        if (now == null || now.isEmpty()) return "no performance mode found among its settings";
        StringBuilder s = new StringBuilder("its own modes:");
        for (Map.Entry<String, String> e : now.entrySet()) s.append(' ').append(e.getKey()).append('=').append(e.getValue());
        return s.toString();
    }

    private void all(Uri table, Map<String, String> to) {
        try (Cursor c = resolver.query(table, new String[] {"name", "value"}, null, null, null)) {
            while (c != null && c.moveToNext()) keep(c.getString(0), c.getString(1), to);
        } catch (RuntimeException e) {
            if (last(null) == null) Live.log("device: its settings cannot be listed: " + e.getMessage());
        }
    }

    private static void keep(String name, String value, Map<String, String> to) {
        if (name != null && value != null && NAME.matcher(name).find() && VALUE.matcher(value).matches()) to.put(name, value);
    }
}
