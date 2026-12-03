// The late-parsed parts of members injected into a specialization are parsed
// before ActOnFinishCXXNonNestedClass, which defines the defaulted default
// constructor of a dllexport class and so needs the default member
// initializers (spike-c-late-parts-instantiation.md, test 8).

// RUN: %clang_cc1 -triple x86_64-windows-msvc -fms-extensions -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics

template <class T> struct __declspec(dllexport) W {
  W() = default;
  static_assert(__builtin_ti_test_parse_members((W *)0, "int m = sizeof(W);"));
};
template struct W<int>;
static_assert(sizeof(W<int>) == sizeof(int));
