// A static data member named through an object (s.npos) whose value a
// precompiled header holds: the bytecode interpreter reads the stored value
// as for S::npos. (std::format with -std=c++26 failed in clangd this way.)

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++26 -x c++-header %t/h.h -emit-pch -o %t/h.pch
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -include-pch %t/h.pch -verify %t/main.cpp

//--- h.h
template <class T> struct View {
  static constexpr unsigned long npos = static_cast<unsigned long>(-1);
  constexpr unsigned long find() const { return npos; }
};
// The value of View<char>::npos is evaluated here and stored in the PCH.
static_assert(View<char>::npos == static_cast<unsigned long>(-1));
template <class C> struct Scan {
  View<C> s;
  constexpr bool viaObject() const { return s.find() == s.npos; }
};

//--- main.cpp
// expected-no-diagnostics
static_assert(Scan<char>{}.viaObject());
