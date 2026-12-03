// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// The substitute builtins (G6): __builtin_meta_can_substitute and
// __builtin_meta_substitute (templ, const info *args, size_t n).

using info = decltype(^^int);

template <class T> struct TS { static constexpr int size = sizeof(T); };
template <class T> using Ptr = T *;
template <class T> constexpr int tsize(T) { return sizeof(T); }
template <class T> constexpr int vsize = sizeof(T);
template <class T> concept Small = sizeof(T) <= 2;
template <long N> struct Num { static constexpr long value = N; };
template <const int &R> struct Ref { static constexpr const int *p = &R; };
struct Pair { int a, b; };
template <Pair P> struct WithPair { static constexpr int sum = P.a + P.b; };
template <template <class> class TT> struct Apply { using type = TT<int>; };
template <class T> requires (sizeof(T) == 4) struct Four {};
template <class T> using Enable = typename T::type;
template <class... Ts> struct Pack { static constexpr int n = sizeof...(Ts); };
template <class T> auto deduced() { return T(); }

constexpr int g = 7;
int h;

consteval info sub_n(info t, const info *a, unsigned long n) {
  return __builtin_meta_substitute(t, a, n); // #sub_builtin
}
consteval bool can_n(info t, const info *a, unsigned long n) {
  return __builtin_meta_can_substitute(t, a, n); // #can_builtin
}
template <class... I> consteval info sub(info t, I... is) {
  info a[] = {is..., ^^void};
  return sub_n(t, a, sizeof...(is)); // #sub_fwd
}
template <class... I> consteval bool can(info t, I... is) {
  info a[] = {is..., ^^void};
  return can_n(t, a, sizeof...(is)); // #can_fwd
}

// Class templates: the specialization's type, not instantiated.
static_assert(sub(^^TS, ^^int) == ^^TS<int>);
static_assert(can(^^TS, ^^char));
static_assert(!can(^^TS));
static_assert(!can(^^TS, ^^int, ^^int));
// Alias templates.
static_assert(__builtin_meta_dealias(sub(^^Ptr, ^^int)) == ^^int *);
// Function templates: the specialization.
static_assert(sub(^^tsize, ^^char) == ^^tsize<char>);
// Variable templates.
static_assert(sub(^^vsize, ^^double) == ^^vsize<double>);
// Concepts: the value of the concept-id.
static_assert(sub(^^Small, ^^char) == __builtin_meta_reflect_constant(true));
static_assert(sub(^^Small, ^^int) == __builtin_meta_reflect_constant(false));
// Values are converted to the parameter's type.
static_assert(sub(^^Num, __builtin_meta_reflect_constant(3)) == ^^Num<3>);
static_assert(sub(^^Num, __builtin_meta_reflect_constant('a')) == ^^Num<97>);
// Objects and variables for reference parameters.
static_assert(sub(^^Ref, __builtin_meta_reflect_object(g)) == ^^Ref<g>);
static_assert(sub(^^Ref, ^^g) == ^^Ref<g>);
static_assert(sub(^^Ref, ^^h) == ^^Ref<h>);
// Class values (template parameter objects).
static_assert(sub(^^WithPair, __builtin_meta_reflect_constant(Pair{1, 2})) ==
              ^^WithPair<Pair{1, 2}>);
// Templates for template template parameters.
static_assert(sub(^^Apply, ^^TS) == ^^Apply<TS>);
// Packs.
static_assert(sub(^^Pack, ^^int, ^^char, ^^long) == ^^Pack<int, char, long>);
static_assert(sub(^^Pack) == ^^Pack<>);

// Invalid template-ids: unsatisfied constraints, substitution failures,
// mismatched kinds, non-constant arguments.
static_assert(!can(^^Four, ^^char));
static_assert(can(^^Four, ^^int));
static_assert(!can(^^Enable, ^^int));
static_assert(!can(^^TS, __builtin_meta_reflect_constant(1)));
static_assert(!can(^^Num, ^^int));
static_assert(!can(^^Num, ^^h));
// A placeholder return type is deduced from the instantiated body.
static_assert(sub(^^deduced, ^^int) == ^^deduced<int>);

// The failure is reported for the immediate invocation and for the
// initializer, each with its notes.
constexpr info bad1 = sub(^^Four, ^^char); // expected-error {{must be initialized by a constant expression}} \
  // expected-error {{call to consteval function 'sub<std::meta::info>' is not a constant expression}} \
  // expected-note 2 {{in call to 'sub<std::meta::info>(^^Four, ^^char)'}}
// expected-note@#sub_builtin 2 {{the template arguments do not form a valid template-id for 'Four'}}
// expected-note@#sub_fwd 2 {{in call to 'sub_n(^^Four, &a[0], 1)'}}
constexpr info bad2 = sub(^^int, ^^int); // expected-error {{must be initialized by a constant expression}} \
  // expected-error {{call to consteval function 'sub<std::meta::info>' is not a constant expression}} \
  // expected-note 2 {{in call to 'sub<std::meta::info>(^^int, ^^int)'}}
// expected-note@#sub_builtin 2 {{expected a reflection of a template, but got a type}}
// expected-note@#sub_fwd 2 {{in call to 'sub_n(^^int, &a[0], 1)'}}
constexpr bool bad3 = can(^^TS, info{}); // expected-error {{must be initialized by a constant expression}} \
  // expected-error {{call to consteval function 'can<std::meta::info>' is not a constant expression}} \
  // expected-note 2 {{in call to 'can<std::meta::info>(^^TS, std::meta::info{})'}}
// expected-note@#can_builtin 2 {{a reflection of a null reflection cannot represent a template argument}}
// expected-note@#can_fwd 2 {{in call to 'can_n(^^TS, &a[0], 1)'}}
