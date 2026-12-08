// An implementation unit of geo's native version: it calls mathc.
native module geo;

extern "C" int mathc_add(int a, int b);

int geo::twice_sum(int a, int b) { return 2 * mathc_add(a, b); }
