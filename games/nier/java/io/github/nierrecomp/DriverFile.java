package io.github.nierrecomp;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * What a custom GPU driver (a .so) is for, from the texts in it: the kernel device that it opens, and MaliSX2's version. No
 * Android in it, for tests/driver_file_test.java.
 */
final class DriverFile {
    /** Before this version MaliSX2 made Pixel phones restart as soon as a game drew (its release notes of 0.7.3). */
    static final String PIXEL_SAFE = "0.7.3";

    // "v1.r44p1-malisx2.0.8.0.s4dbc107a5918", its Vulkan driverInfo
    private static final Pattern MALISX2 = Pattern.compile("-malisx2\\.(\\d{1,4})\\.(\\d{1,4})\\.(\\d{1,4})");

    private final boolean kgsl, mali;
    private final int[] malisx2;  // null: another driver

    private DriverFile(String texts) {
        kgsl = texts.contains("/dev/kgsl");
        mali = texts.contains("/dev/mali");
        Matcher m = MALISX2.matcher(texts);
        malisx2 = m.find() ? numbers(m.group(1), m.group(2), m.group(3)) : null;
    }

    static DriverFile read(InputStream in) throws IOException {
        ByteArrayOutputStream all = new ByteArrayOutputStream();
        byte[] buf = new byte[65536];
        int n;
        while ((n = in.read(buf)) > 0) all.write(buf, 0, n);
        return new DriverFile(all.toString("ISO-8859-1"));
    }

    /** It names the other kind's device and not this one's. A driver that names neither (Qualcomm's own may not) is let through. */
    boolean forAnotherGpu(boolean onMali) { return onMali ? kgsl && !mali : mali && !kgsl; }

    boolean restartsPixels() {
        if (malisx2 == null) return false;
        String[] safe = PIXEL_SAFE.split("\\.");
        int[] from = numbers(safe[0], safe[1], safe[2]);
        for (int k = 0; k < from.length; k++)
            if (malisx2[k] != from[k]) return malisx2[k] < from[k];
        return false;
    }

    /** "0.8.0"; empty for another driver. */
    String malisx2() { return malisx2 == null ? "" : malisx2[0] + "." + malisx2[1] + "." + malisx2[2]; }

    private static int[] numbers(String a, String b, String c) {
        return new int[] {Integer.parseInt(a), Integer.parseInt(b), Integer.parseInt(c)};
    }
}
