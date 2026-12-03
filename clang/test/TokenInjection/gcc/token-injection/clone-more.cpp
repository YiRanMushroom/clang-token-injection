// Converted from gcc/testsuite/g++.dg/token-injection/clone-more.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 2.7 - declaration cloning beyond the paper's examples: free
// functions and function templates, static members, operators, conversion
// functions, constructors, explicit object parameters, members of a class
// template specialization with default arguments, constraints.

#include <concepts>
#include <meta>
#include <type_traits>
#include <utility>

using namespace std::meta;

// --- free function and free function template: the forwarding call names
// the source by entity, the receiver is not used.
namespace lib {
  int twice(int x) { return 2 * x; }
  template <class R, class A> R to(A a) { return R(a); }
  template <std::integral I> I next(I i) requires (sizeof(I) >= 4) { return i + 1; }
  template <class T, int N = 3> int arr(T (&)[N]) { return N; }
}
namespace wrap {
  consteval {
    for (info f : {^^lib::twice, ^^lib::to, ^^lib::next, ^^lib::arr}) {
      auto d = declaration_of(f);
      queue_injection(^^{ \(d) { return \(forwarding_call_for(d, ^^{ })) + 1; } });
    }
  }
}

// --- a class with every kind of member function
struct Src {
  int n = 0;
  Src() = default;
  explicit Src(int a, int b = 5) : n(a + b) { }
  static int stat(int v) { return v + 1; }
  template <class T> static T stat_t(T v) { return v; }
  Src& operator+=(int d) { n += d; return *this; }
  int operator()(int a, int b) const { return a * b + n; }
  explicit operator bool() const { return n != 0; }
  template <class T> operator T*() const { return nullptr; }
  template <class Self> int self_get(this Self&& self, int add) { return self.n + add; }
  int va(int first, ...) { return first; }
  auto deduced(int x) const { return x + 0.5; }
};

struct Wrap {
  Src impl;
  consteval {
    for (info m : members_of(^^Src, access_context::unchecked())) {
      if (!(is_function(m) || is_function_template(m)) || is_special_member_function(m))
        continue;
      if (is_constructor(m)) {
        // a constructor clone needs the new class's name
        auto d = declaration_of(m, {.name = ^^{ Wrap }});
        queue_injection(^^{ public: \(d) : impl(\(argument_list_for(d))) { } });
        continue;
      }
      if (has_identifier(m) && identifier_of(m) == "va")
        continue;       // a C variadic cannot be forwarded
      auto d = declaration_of(m);
      // In a clone with an explicit object parameter the object is p0.
      auto recv = has_identifier(m) && identifier_of(m) == "self_get"
		  ? ^^{ p0.impl } : ^^{ impl };
      queue_injection(^^{ public: \(d) { return \(forwarding_call_for(d, recv)); } });
    }
    // va: cloned with the ellipsis; the named parameters are usable
    auto v = declaration_of(^^Src::va);
    queue_injection(^^{ public: \(v) { return impl.va(\(argument_list_for(v))); } });
  }
  Wrap() = default;
};

// --- members of a class template specialization: default arguments and
// types are those of the specialization
template <class T>
struct Box {
  T v{};
  T get_or(T dflt = T(7)) const { return v ? v : dflt; }
  template <class U> U as(U scale = U(2)) const { return U(v) * scale; }
  template <class U> requires std::convertible_to<U, T> void set(U&& u) { v = u; }
  void only_int() requires std::same_as<T, int> { }
};
struct BoxInt {
  Box<int> impl;
  consteval {
    for (info m : members_of(^^Box<int>, access_context::unchecked())) {
      if (!(is_function(m) || is_function_template(m)) || is_special_member_function(m))
        continue;
      auto d = declaration_of(m);
      queue_injection(^^{ public: \(d) { return \(forwarding_call_for(d, ^^{ impl })); } });
    }
  }
};
template <class T> concept can_next = requires (T t) { wrap::next(t); };
template <class B> concept can_set_ptr = requires (B b) { b.set(nullptr); };

int main() {
  if (wrap::twice(3) != 7) __builtin_abort();
  if (wrap::to<long>(3) != 4) __builtin_abort();
  static_assert(std::is_same_v<decltype(wrap::to<long>(3)), long>);
  if (wrap::next(4) != 6) __builtin_abort();
  static_assert(!can_next<double>);     // the template-head constraint
  static_assert(!can_next<short>);      // the trailing requires-clause
  int a5[5];
  if (wrap::arr(a5) != 6) __builtin_abort();

  Wrap w(1);                 // the constructor clone with its default argument
  if (w.impl.n != 6) __builtin_abort();
  static_assert(!std::is_convertible_v<int, Wrap>);   // explicit was cloned
  if (Wrap::stat(1) != 2) __builtin_abort();
  if (Wrap::stat_t(1.5) != 1.5) __builtin_abort();
  static_assert(std::is_same_v<decltype(w += 1), Src&>);
  w += 4;
  if (w.impl.n != 10) __builtin_abort();
  if (w(2, 3) != 16) __builtin_abort();
  if (!w) __builtin_abort();
  static_assert(!std::is_convertible_v<Wrap, bool>);
  int* p = w;
  if (p) __builtin_abort();
  if (w.self_get(1) != 11) __builtin_abort();
  if (w.va(3, 4, 5) != 3) __builtin_abort();
  if (w.deduced(1) != 1.5) __builtin_abort();

  BoxInt b;
  if (b.get_or() != 7) __builtin_abort();
  if (b.as<long>() != 0) __builtin_abort();
  b.set(4L);
  if (b.get_or() != 4 || b.as<double>() != 8.0) __builtin_abort();
  static_assert(!can_set_ptr<BoxInt>);
  b.only_int();
}
