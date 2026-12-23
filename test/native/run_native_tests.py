Import("env")

env.AddCustomTarget(
    name="run-native-tests",
    dependencies="$BUILD_DIR/${PROGNAME}$PROGSUFFIX",
    actions=['"$BUILD_DIR/${PROGNAME}$PROGSUFFIX"'],
    title="Run native tests",
    description="Build and run the native tests on this computer",
)
