// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:            -Wunsafe-buffer-usage -fsafe-buffer-usage-suggestions \
// RUN:            -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s
//
// -Wunsafe-buffer-usage fix-its for uses of a variable written as a splice
// (STRESS-UNSAFE-BUFFER). The gadgets claim a spliced use like a name, and a
// fix-it rewrites the whole splice `[: r :]` as written: it inserts after its
// `:]`, or copies its text where the fix-it repeats the variable (the name
// could be hidden at the use, see hidden_name).

void foo(int *);

void pre_increment() {
  int *p = new int[10];
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:3-[[@LINE-1]]:8}:"std::span<int> "
  // CHECK: fix-it:"{{.*}}":{[[@LINE-2]]:12-[[@LINE-2]]:12}:"{"
  // CHECK: fix-it:"{{.*}}":{[[@LINE-3]]:23-[[@LINE-3]]:23}:", 10}"
  foo(++[: ^^p :]);
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:7-[[@LINE-1]]:18}:"([: ^^p :] = [: ^^p :].subspan(1)).data()"
  p[5] = 1;
}

void add_assign(unsigned n) {
  int *p = new int[10];
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:3-[[@LINE-1]]:8}:"std::span<int> "
  [: ^^p :] += 2;
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:3-[[@LINE-1]]:15}:"[: ^^p :] = [: ^^p :].subspan("
  // CHECK: fix-it:"{{.*}}":{[[@LINE-2]]:17-[[@LINE-2]]:17}:")"
  constexpr unsigned k = 3;
  p += [: ^^k :];
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:3-[[@LINE-1]]:7}:"p = p.subspan("
  // CHECK: fix-it:"{{.*}}":{[[@LINE-2]]:17-[[@LINE-2]]:17}:")"
  p += 10;
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:3-[[@LINE-1]]:7}:"p = p.subspan("
  // CHECK: fix-it:"{{.*}}":{[[@LINE-2]]:10-[[@LINE-2]]:10}:")"
  p[5] = 1;
}

void call_argument() {
  int *p = new int[10];
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:3-[[@LINE-1]]:8}:"std::span<int> "
  p[5] = 1;
  foo([: ^^p :]);
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:16-[[@LINE-1]]:16}:".data()"
  foo(([: ^^p :]));
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:17-[[@LINE-1]]:17}:".data()"
}

void dereference() {
  int *p = new int[10];
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:3-[[@LINE-1]]:8}:"std::span<int> "
  p[5] = 1;
  *[: ^^p :] = 3;
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:3-[[@LINE-1]]:4}:""
  // CHECK: fix-it:"{{.*}}":{[[@LINE-2]]:13-[[@LINE-2]]:13}:"[0]"
}

void address_of_subscript() {
  int *p = new int[10];
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:3-[[@LINE-1]]:8}:"std::span<int> "
  p[5] = 1;
  foo(&[: ^^p :][3]);
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:7-[[@LINE-1]]:20}:"&[: ^^p :].data()[3]"
  foo(&[: ^^p :][0]);
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:7-[[@LINE-1]]:20}:"[: ^^p :].data()"
}

void hidden_name() {
  int *p = new int[10];
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:3-[[@LINE-1]]:8}:"std::span<int> "
  constexpr auto r = ^^p;
  {
    int p = 0;
    foo(++[: r :]);
    // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:9-[[@LINE-1]]:18}:"([: r :] = [: r :].subspan(1)).data()"
  }
  [: r :][5] = 1;
}

void array_to_pointer(unsigned idx) {
  int buffer[10];
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:3-[[@LINE-1]]:17}:"std::array<int, 10> buffer"
  int *ptr;
  ptr = [: ^^buffer :];
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:23-[[@LINE-1]]:23}:".data()"
  buffer[idx] = 0;
}

void address_of_spliced(unsigned idx) {
  int x = 0;
  int *p = &[: ^^x :];
  // CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:3-[[@LINE-1]]:8}:"std::span<int> "
  // CHECK: fix-it:"{{.*}}":{[[@LINE-2]]:12-[[@LINE-2]]:12}:"{"
  // CHECK: fix-it:"{{.*}}":{[[@LINE-3]]:22-[[@LINE-3]]:22}:", 1}"
  p[idx] = 1;
}
