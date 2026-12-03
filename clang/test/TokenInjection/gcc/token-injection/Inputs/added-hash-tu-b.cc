// Second translation unit of added-hash-tu.C: same, counter and bump with
// the same tokens (other spacing, other order), differs with another body,
// no only_in_a.

#include <meta>

static consteval std::meta::token_sequence
added ()
{
  return ^^{
    int differs () const { return x + 2000; }
    int same () const { return x+1; }

    static int bump () { static int n = 0;  return ++n; }
    static inline int counter
      = 0;
  };
}

#include "added-hash-tu.h"

using pmf = int (Shared::*) () const;

pmf b_same () { return &Shared::same; }
int *b_counter () { return &Shared::counter; }
int b_bump () { return Shared::bump (); }
int b_differs (const Shared &s) { return s.differs (); }
int b_call_differs (const Shared &s) { return call_differs (s); }
int b_template (const Shared &s) { return call_member<&Shared::differs> (s); }
int
b_template_same (const Shared &s)
{
  return call_member<&Shared::same> (s);
}
