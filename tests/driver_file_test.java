// games/nier/java/.../DriverFile.java, what an imported GPU driver is for:
//   javac -d /tmp/driver games/nier/java/io/github/nierrecomp/DriverFile.java tests/driver_file_test.java && java -cp /tmp/driver io.github.nierrecomp.DriverFileTest
// With paths of real drivers after it, prints what it makes of each.
package io.github.nierrecomp;

import java.io.ByteArrayInputStream;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;

final class DriverFileTest {
    private static int failed;

    private static void check(boolean ok, String what) {
        System.out.println((ok ? "ok: " : "FAILED: ") + what);
        if (!ok) failed++;
    }

    private static DriverFile of(String texts) throws IOException {
        return DriverFile.read(new ByteArrayInputStream(("\177ELF\0\377\0" + texts + "\0\1").getBytes("ISO-8859-1")));
    }

    private static DriverFile malisx2(String version) throws IOException {
        return of("/dev/mali0\0v1.r44p1-malisx2." + version + ".s4dbc107a5918");
    }

    public static void main(String[] args) throws IOException {
        DriverFile turnip = of("/dev/kgsl-3d0"), both = of("/dev/kgsl-3d0\0/dev/mali0"), neither = of("vulkan");
        check(turnip.forAnotherGpu(true) && !turnip.forAnotherGpu(false), "Turnip: for Adreno only");
        check(malisx2("0.8.0").forAnotherGpu(false) && !malisx2("0.8.0").forAnotherGpu(true), "MaliSX2: for Mali only");
        check(!both.forAnotherGpu(true) && !both.forAnotherGpu(false), "one that opens both: let through");
        check(!neither.forAnotherGpu(true) && !neither.forAnotherGpu(false), "one that tells nothing: let through");

        check(malisx2("0.7.2").restartsPixels() && malisx2("0.1.14").restartsPixels(), "before 0.7.3: restarts a Pixel");
        check(!malisx2("0.7.3").restartsPixels() && !malisx2("0.7.10").restartsPixels(), "0.7.3 and 0.7.10: do not");
        check(!malisx2("0.8.0").restartsPixels() && !malisx2("1.0.0").restartsPixels(), "0.8.0 and 1.0.0: do not");
        check(!turnip.restartsPixels() && turnip.malisx2().isEmpty(), "another driver has no MaliSX2 version");
        check(malisx2("0.7.2").malisx2().equals("0.7.2"), "the version as text");

        for (String path : args)
            try (InputStream in = new FileInputStream(path)) {
                DriverFile d = DriverFile.read(in);
                System.out.println(path + ": MaliSX2 \"" + d.malisx2() + "\", not for Mali " + d.forAnotherGpu(true) + ", not for Adreno "
                        + d.forAnotherGpu(false) + ", restarts Pixels " + d.restartsPixels());
            }
        System.exit(failed == 0 ? 0 : 1);
    }
}
