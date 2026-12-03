// Read tracking of open classes (-ftoken-injection-verify-open-reads): a read
// of a property of a class while it is being defined whose answer changes
// before the class is complete is an error. The reader here is the test hook
// (mode 3: reads isAggregate, isPolymorphic, isEmpty); the changes come from
// later members and from an added base.
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -ftoken-injection-verify-open-reads -verify %s

#define READ() static_assert(__builtin_ti_test_generic3(3, 0))
#define ADD_BASE(B) static_assert(__builtin_ti_test_generic3(1, (B *)0))

// Answers that stay right: no error.
struct Stable {
  int a;
  READ();
  int b;
};

// A later virtual function: no longer an aggregate, polymorphic, not empty.
struct Later { // expected-error {{open read: Aggregate of class 'Later' was read as 1 while the class was being defined, and is 0 at the end of its member specification}} \
                  expected-error {{open read: Polymorphic of class 'Later' was read as 0 while the class was being defined, and is 1 at the end of its member specification}} \
                  expected-error {{open read: Empty of class 'Later' was read as 1 while the class was being defined, and is 0 at the end of its member specification}}
  READ();
  virtual void f();
};

// The note names the member declared last before the read.
struct After { // expected-error {{open read: Empty of class 'After' was read as 1}}
  void g(); // expected-note {{read after this member was declared}}
  READ();
  int x;
};

// A second read after the change reports the first one.
struct Twice { // expected-error {{open read: Empty of class 'Twice' was read as 1 while the class was being defined, and is 0 at a later read}}
  READ();
  int x;
  READ();
};

// An injection changes the answer: a base added after the read.
struct Poly { virtual ~Poly(); };
struct Injected { // expected-error {{open read: Aggregate of class 'Injected' was read as 1}} \
                     expected-error {{open read: Polymorphic of class 'Injected' was read as 0}} \
                     expected-error {{open read: Empty of class 'Injected' was read as 1}}
  READ();
  ADD_BASE(Poly);
};

// A complete class is not tracked.
struct Complete { int x; };
static_assert(__is_aggregate(Complete));
