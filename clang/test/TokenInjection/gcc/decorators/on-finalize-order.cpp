// Converted from gcc/testsuite/g++.dg/decorators/on-finalize-order.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// on_finalize: the metafunctions run on the final entity in the order they were attached (decorators in the order written, then the chain of each result), those an on_finalize returns after all of them; there are no void decorators (a decorator that only acts on the final entity returns on_finalize).  The full order for a class: member decorators as the members are parsed, at the closing brace the class decorators on the open class, then its work queue (the members' on_class_completing), then the class is completed, then the class's on_finalize, then the members'

#include <meta>
#include <string>

using namespace std::meta;

std::string &log() {
  static std::string s;
  return s;
}

consteval void fd(info) { at_runtime(^^{ log() += "d"; }); }
consteval decorator_result fa(info) {
  at_runtime(^^{ log() += "a"; });
  return on_finalize(^^fd);
}
consteval void fb(info) { at_runtime(^^{ log() += "b"; }); }
consteval void fc(info) { at_runtime(^^{ log() += "c"; }); }

consteval decorator_result ab(info) {
  return on_finalize(^^fa).with_next(on_finalize(^^fb));
}
// The former void decorator: on_finalize of itself.
consteval decorator_result c(info) { return on_finalize(^^fc); }
// A decorator that does nothing between them.
consteval decorator_result nothing(info) { return keep(); }

@ab @nothing @c struct S { int x; };
static_assert(nonstatic_data_members_of(^^S, access_context::unchecked()).size() == 1);

// The order for a class and its members.
consteval void cls_fin(info) { at_runtime(^^{ log() += "|C"; }); }
consteval decorator_result cls(info) { return on_finalize(^^cls_fin); }
consteval void mem_fin(info m) {
  at_runtime(^^{ log() += \(str_lit(identifier_of(m))); });
}
consteval decorator_result mem_occ_fn(info) {
  at_runtime(^^{ log() += "o"; });
  return keep();
}
consteval decorator_result mem(info) {
  return on_finalize(^^mem_fin).with_next(on_class_completing(^^mem_occ_fn));
}

@cls struct K {
  @mem void f() { }
  @mem int g;
};

int main() {
  if (log() != "abcdoo|Cfg")
    {
      __builtin_printf("%s\n", log().c_str());
      __builtin_abort();
    }
}
