// Second translation unit of at-runtime-tu.C.

#include <meta>

extern int tu_mask;

consteval { std::meta::at_runtime(^^{ tu_mask |= 2; }); }
