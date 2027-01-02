// games/nier/java/.../PurpleVk.java, the GPUs that PurpleVK is offered on and its download (from a server in here):
//   javac -d /tmp/purple games/nier/java/io/github/nierrecomp/PurpleVk.java tests/purple_vk_test.java && java -cp /tmp/purple io.github.nierrecomp.PurpleVkTest
package io.github.nierrecomp;

import com.sun.net.httpserver.HttpServer;
import java.io.File;
import java.io.IOException;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.nio.file.Files;
import java.security.MessageDigest;

final class PurpleVkTest {
    private static int failed;

    private static void check(boolean ok, String what) {
        System.out.println((ok ? "ok: " : "FAILED: ") + what);
        if (!ok) failed++;
    }

    private static boolean offered(String renderer) { return PurpleVk.fits(PurpleVk.model(renderer), 33); }

    public static void main(String[] args) throws Exception {
        for (String yes : new String[] {"Adreno (TM) 740", "Adreno (TM) 650", "Adreno (TM) 830", "Turnip Adreno (TM) 750"}) check(offered(yes), yes);
        for (String no : new String[] {"Adreno (TM) 710", "Adreno (TM) 720", "Adreno (TM) 540", "Adreno X1-85", "Mali-G715", "", null}) check(!offered(no), "not: " + no);
        check(!PurpleVk.fits(740, 29), "not before Android 11");

        String url = PurpleVk.PAGE + "/download/" + PurpleVk.TAG + "/driver.adpkg.zip", sha = "ab".repeat(32);
        String about = "{\"assets\":[{\"digest\":\"sha256:" + sha + "\",\"browser_download_url\":\"" + url + "\"}],\"zipball_url\":\"x\"}";
        check(url.equals(PurpleVk.file(about)) && sha.equals(PurpleVk.sha256(about)), "the file and its digest");
        check(PurpleVk.file(about.replace("MrPurple666", "someone")) == null, "not from elsewhere");
        check(PurpleVk.sha256(about.replace("\"sha256:" + sha + "\"", "null")) == null, "no digest");

        byte[] data = new byte[3 << 20];
        new java.util.Random(1).nextBytes(data);
        StringBuilder real = new StringBuilder();
        for (byte b : MessageDigest.getInstance("SHA-256").digest(data)) real.append(String.format("%02x", b));
        HttpServer server = HttpServer.create(new InetSocketAddress(InetAddress.getLoopbackAddress(), 0), 0);
        server.createContext("/moved", x -> {
            x.getResponseHeaders().set("Location", "/file");
            x.sendResponseHeaders(302, -1);
            x.close();
        });
        server.createContext("/file", x -> {
            x.sendResponseHeaders(200, data.length);
            x.getResponseBody().write(data);
            x.close();
        });
        server.start();
        try {
            String at = "http://127.0.0.1:" + server.getAddress().getPort();
            File to = File.createTempFile("purple", null);
            check(PurpleVk.download(at + "/moved", to, real.toString(), (done, all) -> all == data.length)
                    && java.util.Arrays.equals(data, Files.readAllBytes(to.toPath())), "downloaded, past a redirect");
            check(!PurpleVk.download(at + "/file", to, null, (done, all) -> done < 1 << 20) && !to.exists(), "stopped: nothing stays");
            try {
                PurpleVk.download(at + "/file", to, sha, (done, all) -> true);
                check(false, "another digest is refused");
            } catch (IOException e) {
                check(!to.exists(), "another digest is refused, and nothing stays");
            }
            try {
                PurpleVk.text(at + "/none");
                check(false, "no such page");
            } catch (IOException e) {
                check("HTTP 404".equals(e.getMessage()), "no such page");
            }
        } finally {
            server.stop(0);
        }
        if (failed > 0) System.exit(1);
    }
}
