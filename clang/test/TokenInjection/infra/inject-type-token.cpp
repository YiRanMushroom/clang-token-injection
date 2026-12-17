// A type token (\(r), r a reflection of a type) is 'typename [: r :]': one
// type specifier, also for a type that is not a type name (a pointer, a
// reference, an array, a function type), used as the type of a declaration,
// in a cast, as a template argument (FIX-TYPETOKEN-TYPELOC).
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics

#include <meta>

struct S { int x; };
template <class T> struct Box { T t; };

consteval { std::meta::queue_injection(^^{ \(^^S*) p1 = nullptr; }); }
consteval { std::meta::queue_injection(^^{ \(^^int*) p2 = nullptr; }); }
consteval { std::meta::queue_injection(^^{ \(^^const S&) r1 = S{1}; }); }
consteval { std::meta::queue_injection(^^{ \(^^S[3]) a1{}; }); }
consteval { std::meta::queue_injection(^^{ \(^^int(*)(S)) f1 = nullptr; }); }
consteval { std::meta::queue_injection(^^{ Box<\(^^S*)> b1{}; }); }
consteval { std::meta::queue_injection(^^{ auto c1 = static_cast<\(^^S*)>(nullptr); }); }
static_assert(__is_same(decltype(p1), S*));
static_assert(__is_same(decltype(p2), int*));
static_assert(__is_same(decltype(r1), const S&));
static_assert(__is_same(decltype(a1), S[3]));
static_assert(__is_same(decltype(f1), int(*)(S)));
static_assert(__is_same(decltype(b1), Box<S*>));
static_assert(__is_same(decltype(c1), S*));

// In a class: a member of a pointer type to the class itself, and a
// function returning one.
struct Node {
  consteval {
    std::meta::queue_injection(^^{
      \(add_pointer(^^Node)) next = nullptr;
      \(add_pointer(^^Node)) self() { return this; }
    });
  }
};
static_assert(__is_same(decltype(Node::next), Node*));
static_assert(__is_same(decltype(Node{}.self()), Node*));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
