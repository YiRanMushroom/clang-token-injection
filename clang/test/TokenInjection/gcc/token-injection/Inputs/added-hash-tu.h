// Shared by added-hash-tu.C and added-hash-tu-b.cc: a class of the global
// module to which each translation unit adds the members its own added ()
// returns, an inline function with external linkage that calls one of
// them, and a function template whose argument is a pointer to an added
// member function.

struct Shared {
  int x = 10;
  consteval { std::meta::queue_injection (added ()); }
};

inline int
call_differs (const Shared &s)
{
  return s.differs ();
}

template <int (Shared::*F) () const>
int
call_member (const Shared &s)
{
  return (s.*F) ();
}
