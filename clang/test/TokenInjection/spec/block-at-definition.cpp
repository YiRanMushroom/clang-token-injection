// By default a plain consteval block in a template runs where the parser
// reaches it, at the definition, once, as a bracketed block does: the code
// after it sees what it injected, an injected member can be defined outside
// the class, and an expression in it that depends on a template parameter is
// an error (spec 3a.3, 3a.4).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s
#include <meta>
using namespace std::meta;

template <class T> int f() {
  consteval { queue_injection(^^{ T s = 1; }); }
  return s;
}
int fi = f<int>();

// A template parameter in a token literal is only a token.
template <class T> struct Box {
  consteval { queue_injection(^^{ T value; }); }
};
static_assert(__is_same(decltype(Box<int>::value), int));

template <class T> struct S {
  consteval { queue_injection(^^{ T k = 1; void g(); }); }
  int f() { return k; }
  int f2() { return this->k; }
  int h();
};
template <class T> int S<T>::h() { return this->k; }
template <class T> void S<T>::g() {}
int si = S<int>{}.f() + S<int>{}.f2() + S<int>{}.h();
void sg() { S<long>{}.g(); }

// current_input() sees what follows the block.
template <class T> struct P {
  consteval {
    if (token_at(current_input()).is_empty())
      queue_injection(^^{ static constexpr int seen = 1; });
    else
      queue_injection(^^{ static constexpr int seen = 2; });
  }
  int x;
};
static_assert(P<int>::seen == 2);

// The block runs once, not at each instantiation; it keeps its access.
template <class T> struct Once {
protected:
  consteval {
    if (current_access() != access_kind::protected_) throw 1;
    queue_injection(^^{ static constexpr int n = 1; });
  }
public:
  static int get() { return n; }
};
int o = Once<int>::get() + Once<char>::get();

// A block in a member function body of a class template, and nested blocks:
// a block the injected tokens contain runs where they are read.
template <class T> struct M {
  int get() {
    int r = 0;
    consteval {
      queue_injection(^^{ consteval { queue_injection(^^{ r = 3; }); } });
    }
    return r;
  }
};
int mi = M<int>{}.get();

// Work that needs the arguments is put off: the block attaches a function
// that runs for each specialization.
consteval decorator_result work(info spec) {
  info t = template_arguments_of(spec)[0];
  if (size_of(t) > 4)
    return add_members(^^{ static constexpr int big = 1; });
  return add_members(^^{ static constexpr int big = 0; });
}
consteval decorator_result per_specialization(info) {
  return on_instantiation(^^work);
}
template <class T> struct Sized {
  consteval {
    queue_meta_function(access_context::current().scope(), ^^per_specialization);
  }
  T v;
};
static_assert(Sized<double>::big == 1);
static_assert(Sized<char>::big == 0);

// The same for a function template: the function decides each body.
consteval decorator_result body_for(info spec) {
  if (size_of(template_arguments_of(spec)[0]) > 4)
    set_body(spec, ^^{ { return 1; } });
  else
    set_body(spec, ^^{ { return 0; } });
  return keep();
}
consteval decorator_result per_function_specialization(info) {
  return on_instantiation(^^body_for);
}
template <class T> constexpr int big() {
  consteval {
    queue_meta_function(access_context::current().scope(),
                        ^^per_function_specialization);
  }
  return -1;
}
static_assert(big<double>() == 1);
static_assert(big<char>() == 0);

// is_well_formed checks the tokens where they would go: template code that
// may name the packs.
template <class... Ts> constexpr int sum(Ts... ts) {
  consteval {
    if (is_well_formed(^^{ return (0 + ... + ts); }))
      queue_injection(^^{ return (0 + ... + ts); });
  }
}
static_assert(sum(1, 2) == 3 && sum() == 0);
template <class... Ts> constexpr int count() {
  consteval {
    if (is_well_formed(^^{ return (0 + ... + Ts); }))
      queue_injection(^^{ return -1; });
    else
      queue_injection(^^{ return int(sizeof...(Ts)); });
  }
}
static_assert(count<int, char>() == 2);

// The block cannot depend on a template parameter.
template <class T> struct Bad {
  consteval {
    for (auto m : nonstatic_data_members_of(^^T, access_context::current())) { } // expected-error {{'^^T' is not a constant expression}} expected-note {{'T' is a template parameter}}
  }
};
template <class T> int bad_fn() {
  consteval { if (sizeof(T) > 4) queue_injection(^^{ int z; }); } // expected-error {{'sizeof(T)' is not a constant expression}} expected-note {{'T' is a template parameter}}
  return 0;
}
