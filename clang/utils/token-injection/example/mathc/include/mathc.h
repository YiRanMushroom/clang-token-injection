// mathc's header. Its users get its include directory and MATHC_API from
// the imported target mathc_api (CMakeLists.txt), as from a package's
// imported target.
#if !defined(MATHC_API) || !defined(MATHC_LIST)
#error "mathc.h: MATHC_API or MATHC_LIST is not defined (a usage requirement of mathc_api)"
#endif
#if !defined(MATHC_OPT_A) || !defined(MATHC_OPT_B)
#error "mathc.h: an option of mathc_api did not arrive"
#endif
extern "C" int mathc_add(int a, int b);
