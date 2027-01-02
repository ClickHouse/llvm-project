; REQUIRES: x86
;; --lto-native-objects-out= lists the native objects of LTO, and
;; --lto-native-objects-in= links them instead of running LTO again.

; RUN: rm -rf %t && split-file %s %t && cd %t
; RUN: opt -module-hash -module-summary a.ll -o a.bc
; RUN: opt -module-hash -module-summary b.ll -o b.bc
; RUN: opt c.ll -o c.bc

;; With a ThinLTO cache, the objects are saved next to the list too (the
;; ThinLTO ones as hard links to the cache entries), so the second link does not
;; need the cache. A first link with the list and objects of an earlier one in
;; place replaces them.
; RUN: ld.lld -shared --thinlto-cache-dir=cache --lto-native-objects-out=list a.bc b.bc c.bc -o first
; RUN: FileCheck %s --check-prefix=LIST < list
; RUN: llvm-nm -n first | FileCheck %s --check-prefix=FIRST
; RUN: ld.lld -shared --thinlto-cache-dir=cache --lto-native-objects-out=list a.bc b.bc c.bc -o first
; RUN: ld.lld -shared --thinlto-cache-dir=cache --symbol-ordering-file=order a.bc b.bc c.bc -o normal
; RUN: rm -rf cache
; RUN: ld.lld -shared --thinlto-cache-dir=cache --symbol-ordering-file=order \
; RUN:   --lto-native-objects-in=list a.bc b.bc c.bc -o reused
; RUN: cmp normal reused
; RUN: llvm-nm -n reused | FileCheck %s --check-prefix=ORDERED

; LIST:      {{^}}lld-lto-native-objects 1{{$}}
; LIST-NEXT: {{^[0-9a-f]{32}$}}
; LIST-NEXT: {{^}}0 ld-temp.o list.0.o{{$}}
; LIST-NEXT: {{^}}1 a.bc list.1.o{{$}}
; LIST-NEXT: {{^}}2 b.bc list.2.o{{$}}
; LIST-NOT:  {{.}}

; FIRST:   T h
; FIRST:   T f
; FIRST:   T g
; ORDERED: T g
; ORDERED: T f
; ORDERED: T h

;; Without a cache, all the objects are saved next to the list.
; RUN: ld.lld -shared --lto-native-objects-out=list2 a.bc b.bc c.bc -o first2
; RUN: FileCheck %s --check-prefix=LIST2 < list2
; RUN: ld.lld -shared --symbol-ordering-file=order --lto-native-objects-in=list2 \
; RUN:   a.bc b.bc c.bc -o reused2
; RUN: cmp normal reused2

; LIST2:      {{^}}0 ld-temp.o list2.0.o{{$}}
; LIST2-NEXT: {{^}}1 a.bc list2.1.o{{$}}
; LIST2-NEXT: {{^}}2 b.bc list2.2.o{{$}}

;; The list is refused for other options, a malformed list, a missing object
;; and other bitcode inputs.
; RUN: not ld.lld -shared --thinlto-cache-dir=cache --lto-native-objects-in=list \
; RUN:   --lto-O1 a.bc b.bc c.bc -o out 2>&1 | FileCheck %s --check-prefix=OTHER
; RUN: not ld.lld -shared --thinlto-cache-dir=cache --lto-native-objects-in=list \
; RUN:   -mllvm -align-loops=32 a.bc b.bc c.bc -o out 2>&1 | FileCheck %s --check-prefix=OTHER
; RUN: echo foo > bad
; RUN: not ld.lld -shared --lto-native-objects-in=bad a.bc b.bc c.bc -o out 2>&1 | \
; RUN:   FileCheck %s --check-prefix=HEADER
; RUN: rm list.0.o
; RUN: not ld.lld -shared --thinlto-cache-dir=cache --lto-native-objects-in=list \
; RUN:   a.bc b.bc c.bc -o out 2>&1 | FileCheck %s --check-prefix=MISSING
; RUN: opt -module-hash -module-summary b2.ll -o b.bc
; RUN: not ld.lld -shared --lto-native-objects-in=list2 a.bc b.bc c.bc -o out 2>&1 | \
; RUN:   FileCheck %s --check-prefix=OTHER

; OTHER:   error: {{.*}}list{{2?}} lists the native objects of other bitcode inputs, symbol resolutions or LTO options
; HEADER:  error: bad is not a list of --lto-native-objects-out
; MISSING: error: cannot open list.0.o:

;--- a.ll
target datalayout = "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-f80:128-n8:16:32:64-S128"
target triple = "x86_64-unknown-linux-gnu"
define void @f() {
  ret void
}

;--- b.ll
target datalayout = "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-f80:128-n8:16:32:64-S128"
target triple = "x86_64-unknown-linux-gnu"
define void @g() {
  ret void
}

;--- b2.ll
target datalayout = "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-f80:128-n8:16:32:64-S128"
target triple = "x86_64-unknown-linux-gnu"
declare void @f()
define void @g() {
  call void @f()
  ret void
}

;--- c.ll
target datalayout = "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-f80:128-n8:16:32:64-S128"
target triple = "x86_64-unknown-linux-gnu"
define void @h() {
  ret void
}

;--- order
g
f
h
