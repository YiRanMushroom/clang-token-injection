// An ordinary module of the library geo. geo's native code imports it, which
// compiles it for the native machine (spec 4.5: import gives the target
// version, compiled for the importer's machine).
export module geohelp;

export int unit() { return 1; }
