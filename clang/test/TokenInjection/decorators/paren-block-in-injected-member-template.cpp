// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// (consteval { }) in the body of a member function template that a decorator
// adds to a class template: the block runs once, where the body is read, and
// is replaced by the statements it queues, which are ordinary template code
// (spec 2.6). The member functions written in the class are parsed first;
// what was found while scanning them for macro calls does not hold for the
// bodies parsed after them.

#include <meta>
using namespace std::meta;

namespace N {
template <class... T> struct Store {
  constexpr Store(T...) {}
  int n = sizeof...(T);
};
}
struct Ref { const int *p; };

consteval token_sequence body() {
  // A declaration first: it is a statement, not an expression.
  return ^^{ N::Store st{1, 2}; return st.n; };
}

consteval decorator_result counted(info c) {
  return add_members(^^{
  public:
    template <typename> static constexpr auto make() { (consteval { queue_injection(body()); }) }
    struct tag {};
    template <typename Tag> static constexpr inline auto content = make<Tag>();
    // Instantiated when it is used, with the class complete.
    template <typename Tag> struct holder { static inline const Ref value = { &content<Tag> }; };
    static constexpr const Ref &ref = holder<tag>::value;
    (consteval { queue_injection(^^{ }); })
  });
}

@counted template <class T> struct B {
  void s() { (void)&this->ref; }
  void call() { s(); }
};

B<int> bi;
static_assert(B<int>::content<B<int>::tag> == 2);
static_assert(B<long>::make<void>() == 2);
