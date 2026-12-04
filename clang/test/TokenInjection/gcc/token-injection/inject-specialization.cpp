// Converted from gcc/testsuite/g++.dg/token-injection/inject-specialization.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.2 — explicit and partial specializations of a template injected into its namespace with queue_injection(ns, ts)
// §2.2 injects `template <> struct formatter<\(ty)>` into ^^std from
// on_complete, §2.5 injects partial specializations of tuple_size /
// tuple_element from on_template_defined.  Here the same shapes come from a
// plain consteval block and target a user namespace (hooks are M9).

#include <cstddef>
#include <meta>
#include <type_traits>

namespace lib {
  template <class T> struct traits { static constexpr int kind = 0; };
  template <class T> struct size_of_tuple;                       // like std::tuple_size
  template <std::size_t I, class T> struct element_of_tuple;     // like std::tuple_element
  template <class T, T v> struct constant { static constexpr T value = v; };
}

struct Config { int amount; };

template <class T>
struct wide_result {
  T hi;
  T lo;
  static constexpr std::meta::info tuple_elements[] = {^^hi, ^^lo};
};

// Explicit specialization for a complete class, as on_complete would do.
consteval void specialize_traits(std::meta::info ty, int kind) {
  queue_injection(^^lib, ^^{
    template <>
    struct traits<\(ty)> {
      static constexpr int kind = \(std::meta::reflect_constant(kind));
      using self = \(ty);
    };
  });
}

// Partial specializations for every specialization of a class template, as
// on_template_defined does in §2.5 (with the paper's `class... Ts` catch-all).
consteval void inject_bindings(std::meta::info tmpl) {
  queue_injection(^^lib, ^^{
    template <class... Ts>
    struct size_of_tuple<\(tmpl)<Ts...>>
        : constant<std::size_t, std::size(\(tmpl)<Ts...>::tuple_elements)>
    { };

    template <std::size_t I, class... Ts>
    struct element_of_tuple<I, \(tmpl)<Ts...>> {
      using type = [: type_of(\(tmpl)<Ts...>::tuple_elements[I]) :];
    };
  });
}

consteval {
  specialize_traits(^^Config, 1);
  specialize_traits(^^int, 2);
  inject_bindings(^^wide_result);
}

static_assert(lib::traits<Config>::kind == 1);
static_assert(std::is_same_v<lib::traits<Config>::self, Config>);
static_assert(lib::traits<int>::kind == 2);
static_assert(lib::traits<long>::kind == 0);                    // primary untouched

static_assert(lib::size_of_tuple<wide_result<long>>::value == 2);
static_assert(std::is_same_v<lib::element_of_tuple<1, wide_result<long>>::type, long>);

// Specializing after the specialization was already instantiated is the
// usual error, reported in the injected tokens.
// clang: reported at the injection site, the tokens in an "expanded from here" note.
static_assert(lib::traits<char>::kind == 0);
constexpr auto too_late = ^^{ template <> struct traits<char> { }; };
consteval { queue_injection(^^lib, too_late); }                         // expected-error {{explicit specialization of 'lib::traits<char>' after instantiation}} expected-note {{injected here}}

// With the one-argument overload from inside the namespace.
namespace lib {
  consteval {
    queue_injection(^^{ template <> struct traits<\(^^double)> { static constexpr int kind = 3; }; });
  }
}
static_assert(lib::traits<double>::kind == 3);
