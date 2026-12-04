// Not part of the program: the error paths, one per -DCASE=n, each a
// compile error whose message CTest checks. CASE 0: the text interface.
#include <meta>
#include "macros.h"

#if CASE == 0
// The failure message of the native function.
constexpr auto t = std::meta::native_call(^^embed_file, ^^{ "no-such-file.glsl" });
#elif CASE == 1
// The typed layer's checked narrowing: int is not a class type.
constexpr auto t = std::meta::native_call(^^describe_fields, ^^{ \(^^int) });
#elif CASE == 2
// The library needs a newer table than the compiler provides.
constexpr auto t = std::meta::native_call(^^needs_v99, ^^{ x });
#elif CASE == 3
// An invalid handle.
constexpr auto t = std::meta::native_call(^^bad_handle, ^^{ x });
#elif CASE == 4
// Diagnostics where the tokens are written: alpha, beta, gamma.
constexpr auto t = std::meta::native_call(^^report_second, ^^{ alpha beta gamma });
#elif CASE == 5
// A gtl::native::token_error at its token.
constexpr auto t = std::meta::native_call(^^read_text, ^^{ "no-such-file.txt" });
#endif
