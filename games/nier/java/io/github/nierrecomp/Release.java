package io.github.nierrecomp;

/**
 * Whether this is the build for others: android/build_nier_apk.sh --public makes PUBLIC true. Such a build keeps the tools
 * for working on the port behind "Developer options" and has no recordings of the game to export (CMake NX_PUBLIC).
 */
final class Release {
    static final boolean PUBLIC = false;

    private Release() {}
}
