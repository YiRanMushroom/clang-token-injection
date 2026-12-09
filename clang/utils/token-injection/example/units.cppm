// units: a module with both versions, and the program links both (spec 4.5):
// main.cpp imports the target version, side.cpp the native version, which the
// build then also compiles for the program's target. The versions' entities
// are distinct, the initializer of scale and version() included.
export native target module units;

int one() { return 1; }
export int scale = one();

#ifdef __GCPP_NATIVE__
export int version() { return 2 * scale; }
#else
export int version() { return 1 * scale; }
#endif
