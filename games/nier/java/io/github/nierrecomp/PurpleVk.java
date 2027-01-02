package io.github.nierrecomp;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.security.MessageDigest;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * PurpleVK, the Turnip driver that the launcher offers on Snapdragon devices: for which GPUs, and its download from its maker's
 * own releases. They name no licence, so no copy of it is kept or shipped here. No Android in it, for tests/purple_vk_test.java.
 */
final class PurpleVk {
    static final String PAGE = "https://github.com/MrPurple666/purple-turnip/releases";

    // One release and not the newest: a newer one may break the game before anyone here has played with it. The tester's logs
    // have the same driver version as this one (27.0.0-devel).
    static final String TAG = "vturnip_mrpurple_T31v2-toasted.adpkg";
    static final String ABOUT = "https://api.github.com/repos/MrPurple666/purple-turnip/releases/tags/" + TAG;

    private static final Pattern FILE = Pattern.compile("\"browser_download_url\"\\s*:\\s*\"("
            + Pattern.quote(PAGE + "/download/") + "[^\"\\\\]+\\.(?:zip|adpkg))\"");
    private static final Pattern DIGEST = Pattern.compile("\"digest\"\\s*:\\s*\"sha256:([0-9a-fA-F]{64})\"");
    private static final Pattern MODEL = Pattern.compile("Adreno\\D*?\\s(\\d{3})(?!\\d)");
    private static final long MOST = 200L << 20;  // bytes: a driver has some 10 MB

    private PurpleVk() {}

    /** The GPU's number from the name that its driver gives ("Adreno (TM) 740"); 0: none, or not of this kind ("Adreno X1-85"). */
    static int model(String renderer) {
        Matcher m = MODEL.matcher(renderer == null ? "" : renderer);
        return m.find() ? Integer.parseInt(m.group(1)) : 0;
    }

    /**
     * The GPUs that its releases name: Adreno 6xx, 7xx and 8xx, from Android 11 on. Not the 710 and 720, which T30 dropped in
     * part because of bugs.
     */
    static boolean fits(int model, int sdk) {
        return sdk >= 30 && model >= 600 && model < 900 && model != 710 && model != 720;
    }

    /** The driver's address in what GitHub says about the release; null: none. */
    static String file(String about) {
        Matcher m = FILE.matcher(about);
        return m.find() ? m.group(1) : null;
    }

    /** Its SHA-256 there; null when GitHub gives none, or more than one file's. */
    static String sha256(String about) {
        Matcher m = DIGEST.matcher(about);
        if (!m.find()) return null;
        String found = m.group(1).toLowerCase(Locale.ROOT);
        return m.find() ? null : found;
    }

    interface Progress {
        /** @param all 0: not known. False stops the download. */
        boolean at(long done, long all);
    }

    static String text(String url) throws IOException {
        HttpURLConnection c = open(url);
        try (InputStream in = c.getInputStream()) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[8192];
            for (int n; (n = in.read(buf)) > 0 && out.size() < 1 << 20; ) out.write(buf, 0, n);
            return out.toString("UTF-8");
        } finally {
            c.disconnect();
        }
    }

    /** False: stopped. An incomplete or different file is an IOException. Either way it does not stay. */
    static boolean download(String url, File to, String sha256, Progress progress) throws IOException {
        boolean good = false;
        HttpURLConnection c = open(url);
        try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(to)) {
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            long all = Math.max(0, c.getContentLengthLong()), done = 0;
            byte[] buf = new byte[65536];
            if (!progress.at(0, all)) return false;
            for (int n; (n = in.read(buf)) > 0; ) {
                out.write(buf, 0, n);
                digest.update(buf, 0, n);
                done += n;
                if (done > MOST) throw new IOException("> " + (MOST >> 20) + " MB");
                if (!progress.at(done, all)) return false;
            }
            if (all > 0 && done != all) throw new IOException(done + " / " + all + " bytes");
            StringBuilder is = new StringBuilder();
            for (byte b : digest.digest()) is.append(String.format(Locale.ROOT, "%02x", b));
            if (sha256 != null && !sha256.contentEquals(is)) throw new IOException("SHA-256: " + is);
            good = true;
            return true;
        } catch (java.security.NoSuchAlgorithmException e) {
            throw new IOException(e);
        } finally {
            c.disconnect();
            if (!good) to.delete();
        }
    }

    private static HttpURLConnection open(String url) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setConnectTimeout(15000);
        c.setReadTimeout(20000);
        c.setRequestProperty("User-Agent", "launcher");  // GitHub wants one
        c.setRequestProperty("Accept-Encoding", "identity");  // else Android hides the length
        int status = c.getResponseCode();
        if (status != 200) {
            c.disconnect();
            throw new IOException("HTTP " + status);
        }
        return c;
    }
}
