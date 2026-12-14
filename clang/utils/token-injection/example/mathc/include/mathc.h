// mathc's header. Its users get its include directory and MATHC_API from
// the imported target mathc_api (CMakeLists.txt), as from a package's
// imported target.
#ifndef MATHC_API
#error "mathc.h: MATHC_API is not defined (a usage requirement of mathc_api)"
#endif
extern "C" int mathc_add(int a, int b);
