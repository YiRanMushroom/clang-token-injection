// A target unit that uses the native version of units (spec 4.5); main.cpp
// uses its target version.
native import units;

int units_native_version() { return version(); }
