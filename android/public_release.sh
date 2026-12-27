# What the build for others is called (build_nier_apk.sh --public). PUBLIC_CODE goes up with every release: Android only
# installs a higher one over an older one. The ID and the signing key must stay the same for good, or it is another app.
PUBLIC_ID=io.github.permanentperegrine.nierautomataduo
PUBLIC_NAME="Nier Automata Duo"
PUBLIC_VERSION=1.1.0
PUBLIC_CODE=10100
# A test of it that installs beside it, as an app of its own (BESIDE=1).
if [ "${BESIDE:-}" = 1 ]; then
    PUBLIC_ID=$PUBLIC_ID.sdtest
    PUBLIC_NAME="Nier Duo SD test"
fi
