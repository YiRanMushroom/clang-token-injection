// recon/spec/behavior.md 1.2, example 1: queue_injection and std::meta::macro need no header.

// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators %s -o %t
// RUN: %t

// no #include, no import
consteval { std::meta::queue_injection(^^{ int a = 1; }); }       // OK
@std::meta::macro
consteval std::meta::token_sequence twice(std::meta::token_sequence, std::meta::token_sequence args) {
  return ^^{ (\(args)) * 2 };
}
int b = twice!(a);                                                // OK: 2

int main() { return b == 2 ? 0 : 1; }
