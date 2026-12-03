// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// G2 predicates: the cases the adapted clang-p2996 tests do not cover, the
// places where this implementation follows the working draft rather than the
// fork, and the predicates of later papers (has_c_language_linkage,
// is_vararg_function). Every assertion holds with the GCC fork as well.

#include <meta>

using namespace std::meta;

// Class and namespace members ([class.mem.general], [basic.namespace.general]):
// aliases, templates and the enumerators of unscoped enumerations are members
// of the enclosing scope; the enumerators of scoped enumerations are not.
namespace ns {
enum E { e1 };
enum class F { f1 };
using A = int;
template <class> struct TT;
struct K {
  enum E { e2 };
  enum class F { f2 };
  using A = int;
  template <class> struct TT;
  template <class> static void stfn();
  template <class> void tfn();
  template <class> static constexpr int tvar = 0;
};
extern "C++" {
int in_linkage_spec;
}
} // namespace ns
static_assert(is_namespace_member(^^ns::e1));
static_assert(!is_class_member(^^ns::e1));
static_assert(!is_namespace_member(^^ns::F::f1));
static_assert(!is_class_member(^^ns::F::f1));
static_assert(is_namespace_member(^^ns::A));
static_assert(is_namespace_member(^^ns::TT));
static_assert(is_namespace_member(^^ns::in_linkage_spec));
static_assert(is_namespace_member(^^ns));
static_assert(!is_namespace_member(^^::));
static_assert(!is_class_member(^^::));
static_assert(is_class_member(^^ns::K::e2));
static_assert(!is_namespace_member(^^ns::K::e2));
static_assert(!is_class_member(^^ns::K::F::f2));
static_assert(is_class_member(^^ns::K::A));
static_assert(is_class_member(^^ns::K::TT));
static_assert(is_class_member(^^ns::K::F));
static_assert(!is_class_member(^^int));
static_assert(is_static_member(^^ns::K::stfn));
static_assert(!is_static_member(^^ns::K::tfn));
static_assert(is_static_member(^^ns::K::tvar));

consteval bool localChecks() {
  struct Local {
    int m;
  };
  int x = 0;
  return !is_class_member(^^Local) && !is_namespace_member(^^Local) &&
         is_class_member(^^Local::m) && has_automatic_storage_duration(^^x) &&
         !has_static_storage_duration(^^x) && !has_linkage(^^x) &&
         !has_linkage(^^Local);
}
static_assert(localChecks());

// Bit-fields: a structured binding that refers to a bit-field is not one
// (the fork says it is).
struct BF {
  int b : 3;
  int : 2;
  int c;
};
auto [bfb, bfc] = BF{1, 2};
static_assert(is_bit_field(^^BF::b));
static_assert(!is_bit_field(^^BF::c));
static_assert(!is_bit_field(^^bfb));
static_assert(is_structured_binding(^^bfb));
static_assert(!is_variable(^^bfb));
static_assert(!has_static_storage_duration(^^bfb));
static_assert(is_nonstatic_data_member(^^BF::b));

// Operators, conversions, literal operators and their templates.
struct Ops {
  Ops &operator=(const Ops &) = default;
  bool operator<(Ops) const;
  template <class T> bool operator>(T) const;
  operator int() const;
  template <class T> operator T *() const;
};
static_assert(is_assignment(^^Ops::operator=));
static_assert(is_copy_assignment(^^Ops::operator=));
static_assert(!is_move_assignment(^^Ops::operator=));
static_assert(is_special_member_function(^^Ops::operator=));
static_assert(is_defaulted(^^Ops::operator=));
static_assert(!is_user_provided(^^Ops::operator=));
static_assert(is_user_declared(^^Ops::operator=));
static_assert(is_operator_function(^^Ops::operator<));
static_assert(!is_special_member_function(^^Ops::operator<));
static_assert(is_const(^^Ops::operator<));
static_assert(is_operator_function_template(^^Ops::operator>));
static_assert(!is_operator_function(^^Ops::operator>));
static_assert(is_conversion_function(^^Ops::operator int));
static_assert(!is_operator_function(^^Ops::operator int));
static_assert(!is_explicit(^^Ops::operator int));
consteval int operator""_w(unsigned long long);
template <char...> consteval int operator""_t();
static_assert(is_literal_operator(^^operator""_w));
static_assert(is_literal_operator_template(^^operator""_t));
static_assert(!is_literal_operator(^^operator""_t));

// Defaulted out of line: defaulted, and user-provided (not defaulted on its
// first declaration).
struct OutOfLine {
  OutOfLine &operator=(const OutOfLine &);
};
OutOfLine &OutOfLine::operator=(const OutOfLine &) = default;
static_assert(is_defaulted(^^OutOfLine::operator=));
static_assert(is_user_provided(^^OutOfLine::operator=));

void deletedFn() = delete;
static_assert(is_deleted(^^deletedFn));
static_assert(!is_user_provided(^^deletedFn));
static_assert(is_user_declared(^^deletedFn));

// Vararg functions and function types, ref-qualifiers, cv-qualifiers.
void va(int, ...);
void nova(int);
static_assert(is_vararg_function(^^va));
static_assert(!is_vararg_function(^^nova));
static_assert(is_vararg_function(^^void(int, ...)));
static_assert(!is_vararg_function(^^void(int)));
static_assert(!is_vararg_function(^^void (*)(int, ...)));
static_assert(is_lvalue_reference_qualified(^^void() &));
static_assert(is_rvalue_reference_qualified(^^void() const &&));
static_assert(is_const(^^void() const &&));
using CVI = const volatile int;
static_assert(is_const(^^CVI));
static_assert(is_volatile(^^CVI));
static_assert(is_const(^^const int[2][3]));
static_assert(!is_const(^^const int *));
static_assert(is_const(^^int *const));
static_assert(!is_const(^^ns));

// noexcept: of a function type and of a function whose exception
// specification is instantiated on demand (through Sema).
template <class T> struct NX {
  void f() noexcept(sizeof(T) > 1);
};
static_assert(is_noexcept(^^NX<int>::f));
static_assert(!is_noexcept(^^NX<char>::f));
static_assert(is_noexcept(^^void() noexcept));
static_assert(!is_noexcept(^^void()));
static_assert(!is_noexcept(^^void (*)() noexcept));

// Linkage.
namespace {
int anonVar;
struct AnonType {};
} // namespace
static int staticVar;
int externVar;
struct ExtType {};
using ExtAlias = ExtType;
extern "C" void cFn();
extern "C" int cVar;
extern "C" {
using CFnType = void();
}
static_assert(has_internal_linkage(^^anonVar));
static_assert(has_internal_linkage(^^AnonType));
static_assert(has_internal_linkage(^^staticVar));
static_assert(!has_external_linkage(^^staticVar));
static_assert(has_external_linkage(^^externVar));
static_assert(has_external_linkage(^^ExtType));
static_assert(has_linkage(^^ExtType));
static_assert(!has_linkage(^^ExtAlias)); // an alias's name has no linkage
static_assert(has_external_linkage(^^cFn));
static_assert(has_c_language_linkage(^^cFn));
static_assert(has_c_language_linkage(^^cVar));
static_assert(!has_c_language_linkage(^^externVar));
static_assert(!has_c_language_linkage(^^ExtType));
static_assert(!has_module_linkage(^^externVar));
static_assert(has_linkage(^^ns));
static_assert(has_external_linkage(^^ns));
static_assert(!has_linkage(^^int));
static_assert(!has_linkage(^^BF::c)); // members other than variables, functions
static_assert(!has_linkage(^^ns::e1)); // enumerators have no linkage here

thread_local int tlv;
static_assert(has_thread_storage_duration(^^tlv));
static_assert(!has_static_storage_duration(^^tlv));
static_assert(has_static_storage_duration(^^externVar));

// Template arguments: a specialization, but not an alias of one.
template <class> struct TC {};
template <class> int TV = 0;
template <class> void TF();
template <class T> using TA = TC<T>;
using TCInt = TC<int>;
static_assert(has_template_arguments(^^TC<int>));
static_assert(has_template_arguments(^^TV<int>));
static_assert(has_template_arguments(^^TF<int>));
static_assert(has_template_arguments(^^TA<int>));
static_assert(!has_template_arguments(^^TCInt));
static_assert(!has_template_arguments(^^TC));
static_assert(!has_template_arguments(^^int));
static_assert(is_alias_template(^^TA));
static_assert(is_type_alias(^^TA<int>));
static_assert(is_type_alias(^^TCInt));
static_assert(!is_type_alias(^^TC<int>));

// Destructors, reflected by their qualified names: user-declared, defaulted,
// implicit (declared by the lookup), deleted.
struct UserDtor {
  ~UserDtor();
};
struct DefaultedDtor {
  ~DefaultedDtor() = default;
};
struct ImplicitDtor {};
struct DeletedDtor {
  ~DeletedDtor() = delete;
};
static_assert(is_destructor(^^UserDtor::~UserDtor));
static_assert(is_special_member_function(^^UserDtor::~UserDtor));
static_assert(is_user_provided(^^UserDtor::~UserDtor));
static_assert(is_class_member(^^UserDtor::~UserDtor));
static_assert(is_function(^^UserDtor::~UserDtor));
static_assert(!is_constructor(^^UserDtor::~UserDtor));
static_assert(!is_const(^^UserDtor::~UserDtor)); // no type in this sense
static_assert(is_defaulted(^^DefaultedDtor::~DefaultedDtor));
static_assert(is_user_declared(^^DefaultedDtor::~DefaultedDtor));
static_assert(!is_user_provided(^^DefaultedDtor::~DefaultedDtor));
static_assert(is_destructor(^^ImplicitDtor::~ImplicitDtor));
static_assert(!is_user_declared(^^ImplicitDtor::~ImplicitDtor));
static_assert(is_defaulted(^^ImplicitDtor::~ImplicitDtor));
static_assert(is_noexcept(^^ImplicitDtor::~ImplicitDtor));
static_assert(is_deleted(^^DeletedDtor::~DeletedDtor));
static_assert(^^ImplicitDtor::~ImplicitDtor == ^^ImplicitDtor::~ImplicitDtor);
static_assert(^^UserDtor::~UserDtor != ^^ImplicitDtor::~ImplicitDtor);

// Final classes and member functions.
struct Final final {};
struct NotFinal {
  virtual void f() final;
  virtual void g();
};
struct Derived : NotFinal {
  void g() override;
};
static_assert(is_final(^^Final));
static_assert(!is_final(^^NotFinal));
static_assert(is_final(^^NotFinal::f));
static_assert(!is_final(^^NotFinal::g));
static_assert(is_override(^^Derived::g));
static_assert(!is_override(^^NotFinal::g));
static_assert(is_virtual(^^Derived::g));
