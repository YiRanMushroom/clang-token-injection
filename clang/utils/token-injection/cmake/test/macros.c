#include <token_injection_native.h>

static char Buf[256];

/* The argument in upper case (MACRO_SUFFIX is appended: check.sh changes it
   to check that app recompiles when the library is relinked). */
TIN_EXPORT tin_result upper(const char *S) {
  int I = 0;
  for (; S[I] && I < 200; ++I)
    Buf[I] = (S[I] >= 'a' && S[I] <= 'z') ? S[I] - 'a' + 'A' : S[I];
  const char *Suffix = MACRO_SUFFIX;
  for (int J = 0; Suffix[J] && I < 255; ++J)
    Buf[I++] = Suffix[J];
  Buf[I] = 0;
  tin_result R = {1, Buf};
  return R;
}
