// Converted from gcc/testsuite/g++.dg/decorators/void-order-self.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -fdecorator-eager-instantiation -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Instantiation order for void decorators: a specialization that is being instantiated (members std::vector<Node<T>>, std::unique_ptr<Node<T>>, std::vector<Node<T>*> of Node<T>) is not completed again, the decorator runs once at the end

#include <meta>
#include <functional>
#include <memory>
#include <vector>

consteval void hashable_fin(std::meta::info cls) {
  std::meta::queue_injection(^^{
    template <> struct std::hash<\(cls)> {
      std::size_t operator()(const \(cls)& n) const { return n.kids.size(); }
    };
  });
}
consteval std::meta::decorator_result hashable(std::meta::info) { return std::meta::on_finalize(^^hashable_fin); }
template <class T> @hashable struct Node {
  T v;
  std::vector<Node<T>> kids;
  std::unique_ptr<Node<T>> next;
  std::vector<Node<T>*> refs;
};

std::size_t f() { return std::hash<Node<int>>{}(Node<int>{1, {}, nullptr, {}}); }
std::size_t g(const std::vector<Node<long>>& v) { return std::hash<Node<long>>{}(v[0]); }
