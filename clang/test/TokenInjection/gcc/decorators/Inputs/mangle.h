// Shared by mangle.C and mangle-tu2.cc: decorated classes whose decorators
// add members that emit symbols (inline member functions and static data
// members that are odr-used), in a chain, in two specializations and in a
// nested class.

#include <meta>

// For each static member function f of the open class adds
// f_fwdK() { return f() + 100; }, for each static data member v adds
// v_fwdK = v + 1 and v_ptrK() { return &v; }; members added by the
// decorators before are seen (a chain).
template <int K>
consteval std::meta::decorator_result forward(std::meta::info cls) {
  auto ctx = std::meta::access_context::unchecked();
  std::meta::token_sequence body = ^^{ public: };
  for (auto m : members_of(cls, ctx)) {
    if (is_function(m) and is_static_member(m) and has_identifier(m))
      body += ^^{ static int \(std::meta::id(identifier_of(m), "_fwd", K))() { return \(m)() + 100; } };
    else if (is_variable(m) and is_static_member(m))
      body += ^^{
	static inline int \(std::meta::id(identifier_of(m), "_fwd", K)) = \(m) + 1;
	static int* \(std::meta::id(identifier_of(m), "_ptr", K))() { return &\(m); }
      };
  }
  return std::meta::add_members(body);
}

namespace geo {
  @forward<1> struct Point {
    static int f() { return 1; }
    static inline int count = 7;
  };
}
// A chain: forward<2> sees f and f_fwd1.
@forward<1> @forward<2> struct Chained {
  static int f() { return 2; }
};
// Per specialization.
template <class T>
@forward<1> struct Box {
  static int f() { return sizeof(T); }
};
// A nested class.
struct Outer {
  @forward<1> struct Inner {
    static int f() { return 3; }
  };
};

inline int sum() {
  return geo::Point::f_fwd1() + geo::Point::count_fwd1 + *geo::Point::count_ptr1()
	 + Chained::f_fwd1_fwd2() + Box<int>::f_fwd1() + Box<long>::f_fwd1()
	 + Outer::Inner::f_fwd1();
}

int tu2();
