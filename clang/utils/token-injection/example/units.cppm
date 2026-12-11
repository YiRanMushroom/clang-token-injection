// units: a module with both versions (spec 4.5). Everyone who imports it gets
// its target version: main.cpp compiled for the program, the native code of
// rec compiled for the native machine. Its native version is seen only by
// units' own native units; its entities are distinct from the target
// version's, the initializer of scale included.
export native target module units;

int one() { return 1; }
export int scale = one();

#ifdef __GCPP_NATIVE__
export int version() { return 2 * scale; }
#else
export int version() { return 1 * scale; }
#endif
