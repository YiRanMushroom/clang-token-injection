// recon/spec/behavior.md 12.1, example 2: the arguments of a decorator after the head may use the template parameters.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

template <int N> consteval decorator_result tag(info e) { annotate(e, reflect_constant(N)); return keep(); }

template <class T> @tag<sizeof(T)> struct Box3 { };

static_assert(annotations_of(^^Box3<double>).size() == 1);
static_assert(extract<int>(annotations_of(^^Box3<double>)[0]) == sizeof(double));
static_assert(extract<int>(annotations_of(^^Box3<char>)[0]) == 1);
static_assert(extract<int>(annotations_of(^^Box3<char[3]>)[0]) == 3);
