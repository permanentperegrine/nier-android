package io.github.nierrecomp;

/** The import on the phone (games/nier/import/nier_import_jni.cpp): run() only in ImportActivity's process. */
final class Importer {
    static {
        System.loadLibrary("nierimport");
    }

    /**
     * What a dump holds: {base game 0/1, update 0/1, the update's version number or -1, is it the right update 0/1, the
     * base game's title ID, signs of an update that could not be read 0/1}.
     * Null when it cannot be read (error()). Reads a few KB.
     */
    static native long[] inspect(int fd, String name, String keysPath, String titleKeysPath);

    /** The same look as text for the player: the titles, what could not be read, the files. */
    static native String report(int fd, String name, String keysPath, String titleKeysPath);

    /** Blocking (updateFd -1: the update is in the base file; romfsDir: where the RomFS goes, "" for dataDir/extract/romfs): 0 when the game and its shaders are ready in dataDir, else see error(). */
    static native int run(int baseFd, String baseName, int updateFd, String updateName, String keysPath,
                          String titleKeysPath, String dataDir, String romfsDir, String workDir, int jobs);

    /** Blocking: an NSZ written as an NSP to path. 0, 1 on an error, 2 written but not identical to the original (error()). */
    static native int toNsp(int fd, String name, String path);

    /** {phase, done, total}: 1 importing the game (MiB), 2 extracting the shaders, 3 translating them, 4 finishing, 5 done, 6 unpacking, 7 converting. */
    static native int[] progress();

    static native String error();

    static native void cancel();

    private Importer() {}
}
