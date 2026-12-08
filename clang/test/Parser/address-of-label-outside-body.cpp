// RUN: %clang_cc1 -fsyntax-only -verify -std=c++20 %s

// The address of a label names a label of the function whose body it is in:
// not in an exception specification parsed after its class is complete, nor
// in a default argument or initializer of a member of a local class. These
// used to declare the label where no declaration can go (an assertion).

struct D {
  void f() noexcept(&&e); // expected-error {{use of address-of-label extension outside of a function body}} \
                          // expected-error {{expected ')'}} expected-note {{to match this '('}}
};

void g() {
  struct L {
    void f() noexcept(&&e); // expected-error {{use of address-of-label extension outside of a function body}} \
                            // expected-error {{expected ')'}} expected-note {{to match this '('}}
    void h(void *p = &&e); // expected-error {{use of address-of-label extension outside of a function body}}
    unsigned long x = sizeof(&&e); // expected-error {{use of address-of-label extension outside of a function body}}
    void k() {
      void *p = &&e;
    e:;
    }
  };
e:;
  void *p = &&e;
}
