// recon/spec/behavior.md 4.5: @gtl::native_only and @gtl::target_only
// (<gtl/native>) keep a declaration in one version only. In the other it is
// as if it were not written: they take the tokens of the declaration (13.2)
// and discard them, so nothing of it is parsed and it may name what exists
// only in its own version. The kept declaration is unchanged, a written
// export included. Outside modules too.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: %{cc} -Xclang -fgcpp-native-build --precompile m.cppm -o m.n.pcm
// RUN: %{cc} --precompile m.cppm -o m.t.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify use-target.cpp -fmodule-file=m=m.t.pcm
// RUN: %{cc} -Xclang -fgcpp-native-build -fsyntax-only -Xclang -verify use-native.cpp -fmodule-file=m=m.n.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify plain.cpp
// RUN: %{cc} -Xclang -fgcpp-native-build -fsyntax-only -Xclang -verify=native plain.cpp

//--- m.cppm
native target module;
#include <gtl/native>
export native target module m;

// Helpers of one version; the other version never declares them.
@gtl::native_only int native_helper() { return 10; }
@gtl::target_only int target_helper() { return 20; }

// Functions: the dropped body names the other version's helper.
@gtl::native_only export int nf() { return native_helper(); }
@gtl::target_only export int tf() { return target_helper(); }

// The same name in both versions.
@gtl::native_only export constexpr int which() { return 1; }
@gtl::target_only export constexpr int which() { return 2; }

// Classes, with member function bodies and default member initializers.
@gtl::native_only export struct NS {
  int v = native_helper();
  int get() const { return v + native_helper(); }
};
@gtl::target_only export struct TS {
  int v = target_helper();
  int get() const { return v + target_helper(); }
};

// Variables.
@gtl::native_only export int nv = native_helper();
@gtl::target_only export int tv = target_helper();

// Function templates (the decorator before the template-head).
@gtl::native_only export template <class T> T nt(T t) { return t + native_helper(); }
@gtl::target_only export template <class T> T tt(T t) { return t + target_helper(); }

// The declarator, bases and members name a type of one version only.
@gtl::native_only struct native_handle { int fd = native_helper(); };
@gtl::native_only export native_handle open_db(const char *path);
@gtl::native_only export struct db : native_handle { native_handle h; };
@gtl::native_only export template <class T> native_handle wrap(T);
@gtl::target_only struct target_handle { int id = target_helper(); };
@gtl::target_only export target_handle open_file(const char *path);

// Kept without export: not visible to importers.
@gtl::native_only int native_private() { return native_helper(); }
@gtl::target_only int target_private() { return target_helper(); }

//--- use-target.cpp
import m;
static_assert(which() == 2);
int a = tf() + tv + TS{}.get() + tt(1);
int b = nf();      // expected-error {{use of undeclared identifier 'nf'}}
int c = nv;        // expected-error {{use of undeclared identifier 'nv'}}
NS d;              // expected-error {{unknown type name 'NS'}}
int e = nt(1);     // expected-error {{use of undeclared identifier 'nt'}}
int f = target_private(); // expected-error {{use of undeclared identifier 'target_private'}}

//--- use-native.cpp
// A native unit of m: it sees m's native version, its own declarations
// included.
native module m;
static_assert(which() == 1);
int a = nf() + nv + NS{}.get() + nt(1);
int b = tf();      // expected-error {{use of undeclared identifier 'tf'}}
int c = tv;        // expected-error {{use of undeclared identifier 'tv'}}
TS d;              // expected-error {{unknown type name 'TS'}}
int e = tt(1);     // expected-error {{use of undeclared identifier 'tt'}}
int f = native_private();

//--- plain.cpp
// Outside modules: the program's build keeps target_only declarations, the
// native build native_only ones.
#include <gtl/native>
@gtl::target_only int x = 1;
@gtl::native_only int x = 2;
@gtl::native_only int n_only = 3;
@gtl::target_only int t_only = 4;
@gtl::native_only struct Y { int f() { return n_only; } };
@gtl::target_only struct Z { int f() { return t_only; } };
int use = x;
Y y; // expected-error {{unknown type name 'Y'}}
Z z; // native-error {{unknown type name 'Z'}}
