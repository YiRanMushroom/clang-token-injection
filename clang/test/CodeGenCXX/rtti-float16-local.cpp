// The type_info of _Float16 and __ibm128 is emitted where it is used: no
// runtime built by clang defines it (EmitFundamentalRTTIDescriptors does not
// emit it), so a catch of them must not need it from the runtime (llvm-mingw's
// libc++abi has no _ZTIDF16_). The types the runtime has stay external.

// RUN: %clang_cc1 -triple x86_64-w64-mingw32 -fcxx-exceptions -fexceptions -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-linux-gnu -fcxx-exceptions -fexceptions -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple powerpc64le-linux-gnu -fcxx-exceptions -fexceptions -emit-llvm -o - %s -DIBM128 | FileCheck %s --check-prefix=PPC

void g();

// CHECK-DAG: @_ZTIDF16_ = linkonce_odr {{.*}}constant { ptr, ptr } { ptr getelementptr inbounds (i8, ptr @_ZTVN10__cxxabiv123__fundamental_type_infoE, i64 16), ptr @_ZTSDF16_ }
// CHECK-DAG: @_ZTIPDF16_ = linkonce_odr
// CHECK-DAG: @_ZTIPDh = external constant ptr
// CHECK-DAG: @_ZTIn = external constant ptr
// PPC-DAG: @_ZTIg = linkonce_odr
void f() {
  try {
    g();
#ifdef IBM128
  } catch (__ibm128) {
#else
  } catch (const _Float16 &) {
  } catch (_Float16 *) {
  } catch (__fp16 *) {
  } catch (__int128) {
#endif
  }
}
