// units: a module with both versions (spec 4.5). Everyone who imports it gets
// its target version: main.cpp compiled for the program, the native code of
// rec compiled for the native machine. Its native version is seen only by
// units' own native units; its entities are distinct from the target
// version's, the initializer of scale included. units_four is native_eval:
// rec's native code, in the same target, calls it in constant evaluation,
// which runs units' native version before app's native library is linked
// (the plan step builds native versions in import order, 4.5).
native target module;
#include <meta>
export native target module units;

int one() { return 1; }
export int scale = one();

#ifdef __GCPP_NATIVE__
export int version() { return 2 * scale; }
#else
export int version() { return 1 * scale; }
#endif

#ifdef __GCPP_NATIVE__
@std::meta::native_consteval_implementation export int units_four() {
  return 4 * scale;
}
#else
@std::meta::native_consteval export consteval int units_four();
#endif
