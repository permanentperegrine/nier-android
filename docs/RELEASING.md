# Making a release

The release is one APK, built with `android/build_nier_apk.sh --public`:

- its own name, app ID and version (`android/public_release.sh`), so it installs beside the original port and the test builds;
- signed with the release key. The key and its password are **not** in this repository. Android only takes an update that is
  signed with the same key, so losing it means that everyone has to uninstall;
- without the recordings of the game's code, texts and memory (CMake `NX_PUBLIC`): they must not end up in the logs that
  players post. The tests stay, hidden until the "Debug" category shows them.

It keeps `nx.log`, unlike `--release` (`NX_RELEASE`). That one also changes a few other things, and was never played with
this fork.

## Steps

1. Raise `PUBLIC_VERSION` and `PUBLIC_CODE` in `android/public_release.sh`. A test of it: `VERSION_SUFFIX=-rc1`.
2. Write `docs/releases/<version>.md`.
3. Run the unit tests: `cmake -S . -B <dir> -G Ninja -DNX_TESTS=ON && cmake --build <dir> && ctest --test-dir <dir>`.
4. `KEYSTORE=<release.keystore> KEYSTORE_PASS=<file with its password> android/build_nier_apk.sh --public`
5. Check that nothing of the recordings is in it (no output):
   `strings private/nier/apk_public/lib/arm64-v8a/libnier.so | grep -E 'code\.txt|nier-probe|nier-progress'`
6. Play **that APK** for one normal session, with the tests off.
7. The notes show a picture from the tag (`docs/images`): change its address if the repository has another name by then.
8. Tag the commit `v<version>`, and make a GitHub release of it with the notes and the APK.

The SHA-256 of the release key's certificate, to check an APK with `apksigner verify --print-certs`:
`90187511880ef323c4af506e375792874bbd898ad6fb7ad72f1d7d96b7380f27`
