// recon/spec/behavior.md 4.5, example 2: importing in native code. `import
// x;` gives the target version of x, compiled for the native machine.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// DEFINE: %{nat} = -fmodule-version=native -fnative-machine
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fnative-machine --precompile macros.cppm -o macros.fn.pcm
// RUN: %{cc} -fnative-machine --precompile sql.cppm -o sql.fn.pcm
// RUN: %{cc} -fnative-machine --precompile extlib.cppm -o extlib.fn.pcm
// RUN: %{cc} %{nat} -fsyntax-only -Xclang -verify gen.cppm -fmodule-file=macros@for-native=macros.fn.pcm \
// RUN:   -fmodule-file=sql@for-native=sql.fn.pcm -fmodule-file=extlib@for-native=extlib.fn.pcm

//--- macros.cppm
export module macros;
export int wrapped();
//--- sql.cppm
export native target module sql;
#ifdef __GCPP_NATIVE__
export int sql_native();
#else
export int sql_target();
#endif
//--- extlib.cppm
export module extlib;
export int ext();
//--- gen.cppm
export native module gen;
import macros;              // the target version: macros wrapped there
import sql;                 // the target version of sql, compiled for the native machine
import extlib;              // the target version of a library's module, compiled for the native target
int use() { return wrapped() + sql_target() + ext(); }
int other = sql_native();   // expected-error {{use of undeclared identifier 'sql_native'}}
