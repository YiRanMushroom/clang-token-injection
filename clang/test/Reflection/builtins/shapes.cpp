// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// The metafunction builtin infrastructure: one test builtin per argument and
// result shape of the calling convention goes through the evaluator-independent
// core and back, in both evaluators.

using info = decltype(^^int);

// info argument and result.
static_assert(__builtin_meta_test_info(^^int) == ^^int);
static_assert(__builtin_meta_test_info(^^int) != ^^char);
static_assert(__builtin_meta_test_info(info{}) == info{});
static_assert(__builtin_meta_is_type(__builtin_meta_test_info(^^int)));
static_assert(!__builtin_meta_is_type(info{}));
// A function parameter and a template parameter as info arguments (the first
// adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942,
// clang/test/Reflection/metafunction.cpp).
consteval bool param_is_type(info r) { return __builtin_meta_is_type(r); }
static_assert(param_is_type(^^int));
template <info R> consteval bool tparam_is_type() {
  return __builtin_meta_is_type(__builtin_meta_test_info(R));
}
static_assert(tparam_is_type<^^int>());

// Integer argument and result.
static_assert(__builtin_meta_test_int(41) == 42);
static_assert(__builtin_meta_test_int(-1) == 0);
consteval long long next(long long x) { return __builtin_meta_test_int(x); }
static_assert(next(next(1)) == 3);

// Pointer plus size: elements read through the evaluator.
constexpr long long arr[] = {1, 2, 3, 4};
static_assert(__builtin_meta_test_sum(arr, 4) == 10);
static_assert(__builtin_meta_test_sum(arr + 1, 2) == 5);
static_assert(__builtin_meta_test_sum(arr, 0) == 0);
static_assert(__builtin_meta_test_count_a("banana", 6) == 3);
consteval long long local_sum() {
  long long a[3] = {5, 6, 7};
  return __builtin_meta_test_sum(a, 3);
}
static_assert(local_sum() == 18);
static_assert(__builtin_meta_test_sum(arr, 5) == 10); // expected-error {{not an integral constant expression}} \
                                                       // expected-note-re 1+ {{{{.*}}}}

// Dummy 'T *' argument carrying a type.
struct S { char c[7]; };
static_assert(__builtin_meta_test_sizeof(static_cast<int *>(nullptr)) == sizeof(int));
static_assert(__builtin_meta_test_sizeof(static_cast<S *>(nullptr)) == 7);

// lvalue argument.
int g;
static_assert(__builtin_meta_test_is_variable(g));
static_assert(!__builtin_meta_test_is_variable(arr[1]));
consteval bool local_is_variable() {
  int x = 0;
  return __builtin_meta_test_is_variable(x);
}
static_assert(local_is_variable());

// String result: a pointer to a static NUL-terminated string.
consteval bool eq(const char *a, const char *b) {
  while (*a && *a == *b) {
    ++a;
    ++b;
  }
  return *a == *b;
}
static_assert(eq(__builtin_meta_test_string(-12), "-12"));
static_assert(__builtin_meta_test_string(7)[0] == '7');
static_assert(__builtin_meta_test_string(7)[1] == '\0');
constexpr const char *str = __builtin_meta_test_string(123);
static_assert(eq(str, "123"));

// A builtin that needs Sema, evaluated with a Sema proxy.
static_assert(__builtin_meta_test_requires_sema());

// A builtin no group implements.
static_assert(__builtin_meta_test_unimplemented(^^int)); // expected-error {{not an integral constant expression}} \
                                                          // expected-note {{'__builtin_meta_test_unimplemented' is not implemented yet}}

// Sema checks of the CustomTypeChecking builtins. A rejected call leaves the
// consteval builtin's name outside an immediate invocation.
void sema_checks() {
  (void)__builtin_meta_test_sizeof(1); // expected-error {{argument 1 of '__builtin_meta_test_sizeof' must be a pointer, not 'int'}} \
                                       // expected-error {{cannot take address of consteval function}}
  (void)__builtin_meta_test_sizeof(); // expected-error {{too few arguments to function call}} \
                                      // expected-error {{cannot take address of consteval function}}
  (void)__builtin_meta_test_is_variable(g, g); // expected-error {{too many arguments to function call}} \
                                               // expected-error {{cannot take address of consteval function}}
}
