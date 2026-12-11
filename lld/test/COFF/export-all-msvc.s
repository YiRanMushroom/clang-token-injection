# REQUIRES: x86
# -export-all-symbols outside the MinGW mode (gcpp native libraries): every
# definition is exported, except those of the MSVC runtime libraries.
# RUN: rm -rf %t.dir && mkdir -p %t.dir/libs
# RUN: llvm-mc -triple=x86_64-windows-msvc %s -filetype=obj -o %t.dir/main.obj
# RUN: echo -e ".global crtfunc\n.text\ncrtfunc:\nret\n" > %t.dir/libs/crtfunc.s
# RUN: llvm-mc -triple=x86_64-windows-msvc %t.dir/libs/crtfunc.s -filetype=obj -o %t.dir/libs/crtfunc.obj
# RUN: rm -f %t.dir/libs/msvcrt.lib
# RUN: llvm-ar rcs %t.dir/libs/msvcrt.lib %t.dir/libs/crtfunc.obj
# RUN: lld-link -dll -noentry -out:%t.dir/a.dll %t.dir/main.obj %t.dir/libs/msvcrt.lib -export-all-symbols -output-def:%t.dir/a.def
# RUN: echo "EOF" >> %t.dir/a.def
# RUN: FileCheck %s < %t.dir/a.def
# Without it, nothing is exported (no dllexport).
# RUN: lld-link -dll -noentry -out:%t.dir/b.dll %t.dir/main.obj %t.dir/libs/msvcrt.lib -output-def:%t.dir/b.def
# RUN: echo "EOF" >> %t.dir/b.def
# RUN: FileCheck %s --check-prefix=NONE < %t.dir/b.def

# CHECK:      EXPORTS
# CHECK-NEXT:     data @1 DATA
# CHECK-NEXT:     func @2
# CHECK-NEXT: EOF

# NONE:      EXPORTS
# NONE-NEXT: EOF

.global func
.global data
.text
func:
  call crtfunc
  ret
.data
data:
  .long 1
