// Second translation unit of macro-mangle-two-tu.C.
#include "macro-mangle-two-tu.h"

template <class T> auto f(T t) -> decltype(t.getv!()) { return t.v; }
template <class T> auto g(T t) -> decltype(t.pick!(w)) { return t.w; }

int use_aux ()
{
  A a;
  return f (a) + g (a);
}
