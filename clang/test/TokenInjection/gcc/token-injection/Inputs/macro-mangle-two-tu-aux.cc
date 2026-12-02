// Second translation unit of macro-mangle-two-tu.C.
#include "macro-mangle-two-tu.h"

template <class T> auto f(T t) -> decltype(t.getv!()) { return t.v; }
template <class T> auto g(T t) -> decltype(t.pick!(w)) { return t.w; }
template <class T> auto k(T t) -> decltype(inc!(t)) { return t + 1; }

int use_aux ()
{
  A a;
  return f (a) + g (a) + k (1);
}
