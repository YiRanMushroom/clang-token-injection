; RUN: llc -mtriple=x86_64-pc-windows-msvc -filetype=obj %s -o - \
; RUN:   | llvm-readobj --sections - | FileCheck %s

; Sections are numbered in the order they are made, so the .CRT$XCU entry of
; an inline variable's initializer (associative with the variable) comes
; before the entry of the initializer emitted after it: the linker keeps
; section order within .CRT$XCU, and the initializers run in that order
; ([basic.start.dynamic]: q is initialized before e). The associative
; section still comes after the section of its key, q.

$q = comdat any

@q = linkonce_odr dso_local global i32 0, comdat, align 4
@e = dso_local global i32 0, align 4

@llvm.global_ctors = appending global [2 x { i32, ptr, ptr }] [
  { i32, ptr, ptr } { i32 65535, ptr @init_q, ptr @q },
  { i32, ptr, ptr } { i32 65535, ptr @init_e, ptr null }]

define linkonce_odr dso_local void @init_q() comdat($q) {
  store i32 1, ptr @q, align 4
  ret void
}

define internal void @init_e() {
  store i32 2, ptr @e, align 4
  ret void
}

; CHECK:      Name: .bss
; CHECK:      IMAGE_SCN_LNK_COMDAT
; CHECK:      Name: .CRT$XCU
; CHECK:      Characteristics [
; CHECK-NEXT:   IMAGE_SCN_ALIGN_8BYTES
; CHECK-NEXT:   IMAGE_SCN_CNT_INITIALIZED_DATA
; CHECK-NEXT:   IMAGE_SCN_LNK_COMDAT
; CHECK:      Name: .CRT$XCU
; CHECK:      Characteristics [
; CHECK-NEXT:   IMAGE_SCN_ALIGN_8BYTES
; CHECK-NEXT:   IMAGE_SCN_CNT_INITIALIZED_DATA
; CHECK-NEXT:   IMAGE_SCN_MEM_READ
