// An implementation unit of geo's native version: it calls mathc.
native module;
#include <mathc.h>
native module geo;

int geo::twice_sum(int a, int b) { return 2 * mathc_add(a, b); }
