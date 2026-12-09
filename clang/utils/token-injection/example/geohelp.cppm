// A native-only module of the library geo: geo imports it natively, so a
// program that imports geo reaches it through geo (the module map names only
// the modules a unit imports itself), and so do the native calls of geo.
native module;
export native module geohelp;

export int unit() { return 1; }
