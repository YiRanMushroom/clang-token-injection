//===--- BuiltinsMeta.td - Builtins for reflection metafunctions ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===-------------------------------------------------------------------------===//

// All metafunctions should be consteval.
class CXXMetaBuiltin<string name, string prototype, list<Attribute> Attrs = []>
    : LangBuiltin<"REFLECTION_LANG"> {
  let Spellings = [!strconcat("__builtin_meta_", name)];
  let Prototype = prototype;
  let Attributes = !listconcat([Consteval], Attrs);
}

// Builtin naming (c++26-milestone.md section 5.2): __builtin_meta_<std name>
// for a builtin that implements one std::meta function, and
// __builtin_meta_<verb>_<noun> for an internal primitive <meta> builds on.
// Each group of builtins has its own file (see clang/AST/MetaGroups.def).

include "clang/Basic/BuiltinsMetaNames.td"
include "clang/Basic/BuiltinsMetaPredicates.td"
include "clang/Basic/BuiltinsMetaMembers.td"
include "clang/Basic/BuiltinsMetaAccess.td"
include "clang/Basic/BuiltinsMetaTypes.td"
include "clang/Basic/BuiltinsMetaSubstitute.td"
include "clang/Basic/BuiltinsMetaDefine.td"
include "clang/Basic/BuiltinsMetaParams.td"
include "clang/Basic/BuiltinsMetaAnnotations.td"
include "clang/Basic/BuiltinsMetaDiag.td"
include "clang/Basic/BuiltinsMetaStrings.td"
include "clang/Basic/BuiltinsMetaVectors.td"
include "clang/Basic/BuiltinsMetaTest.td"
