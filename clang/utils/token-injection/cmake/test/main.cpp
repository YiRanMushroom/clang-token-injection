#include <cstdio>
#include <token_injection_native.h>

extern "C" tin_result upper(const char *);

// Replaced by the text the native function returns, at compile time.
const char *Text = __builtin_ti_test_native_call_text(upper, "abc");

int main() { std::puts(Text); }
