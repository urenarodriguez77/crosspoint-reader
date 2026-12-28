"""Leaves out the lib/hal files that ports/t002-moss/src replaces for the deck."""

Import("env")  # noqa: F821  (SCons global)

for name in ("HalDisplay.cpp", "HalGPIO.cpp", "HalPowerManager.cpp"):
    env.AddBuildMiddleware(lambda _env, _node: None, "*/lib/hal/" + name)  # noqa: F821
