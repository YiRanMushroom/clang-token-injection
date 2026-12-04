// Read tracking of open classes (-ftoken-injection-verify-open-reads): a read
// of a property of a class while it is being defined whose answer changes
// before the class is complete is an error. The reader here is the test hook
// (mode 3: reads isAggregate, isPolymorphic, isEmpty) or a lookup in the class
// scope; the changes come from later members and from an added base.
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

// A name looked up in the class scope searches the bases: a base added later
// that declares the name changes the answer ([basic.scope.class];
// OC-READTRACK-BASES).
typedef int G;
struct WithG { using G = char; }; // expected-note {{now also finds this declaration}}
struct LookupBases { // expected-error {{open read: lookup of 'G' in the bases of class 'LookupBases' found 0 declarations while the class was being defined, and finds 1 at the end of its member specification}}
  G g;
  ADD_BASE(WithG);
};

// A base that does not declare the names looked up: no error.
struct Empty2 {};
struct LookupOther {
  G g;
  ADD_BASE(Empty2);
};

// The overriders among the earlier members are found again when the base is
// added: no error.
struct VirtualF { virtual void f(); };
struct EarlierMethod {
  void f();
  ADD_BASE(VirtualF);
};

// A complete class is not tracked.
struct Complete { int x; };
static_assert(__is_aggregate(Complete));
