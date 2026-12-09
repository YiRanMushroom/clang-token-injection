// A plain module of the library geo: target only, no native version. The
// native build of geo (its twin) compiles it empty.
export module tally;

export int tally(int a, int b) { return a + b; }
