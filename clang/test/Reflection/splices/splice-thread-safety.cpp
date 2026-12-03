// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify -Wthread-safety -Wthread-safety-beta %s -fexperimental-new-constant-interpreter
//
// -Wthread-safety sees through resolved splices (STRESS-THREAD-SAFETY): a
// spliced member, a spliced member function callee and a spliced capability
// in an attribute behave as the names they designate.

struct __attribute__((capability("mutex"))) Mutex {
  void Lock() __attribute__((acquire_capability()));
  void Unlock() __attribute__((release_capability()));
};

struct S {
  Mutex mu;
  int *p __attribute__((pt_guarded_by(mu)));
};

void pt_guarded(S &s) {
  *s.[: ^^S::p :] = 1; // expected-warning {{writing the value pointed to by 'p' requires holding mutex 's.mu' exclusively}}
  s.mu.Lock();
  *s.[: ^^S::p :] = 1;
  s.mu.Unlock();
}

struct Data {
  void set(int);
};

class Foo {
  Mutex mu_;
  Data data_ __attribute__((guarded_by(mu_)));

  void test() {
    data_.[: ^^Data::set :](0); // expected-warning {{reading variable 'data_' requires holding mutex 'mu_'}}
  }
};

struct Graph {
  Mutex mu_;
};

void LockAllGraphs() __attribute__((acquire_capability(&[: ^^Graph::mu_ :])));
void UnlockAllGraphs() __attribute__((release_capability(&[: ^^Graph::mu_ :])));

struct Node {
  int a __attribute__((guarded_by(&[: ^^Graph::mu_ :])));
};

void existential() {
  Node n;
  n.a = 0; // expected-warning {{writing variable 'a' requires holding mutex '&Graph::mu_' exclusively}}
  LockAllGraphs();
  n.a = 0;
  UnlockAllGraphs();
}
