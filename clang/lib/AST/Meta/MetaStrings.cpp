//===--- MetaStrings.cpp - Metafunctions: gtl::string --------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The operations of gtl::string (recon/spec/behavior.md 17.6,
// clang/include/clang/Basic/BuiltinsMetaStrings.td): the text is read once,
// the result made in C++ and handed back as a new static string.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticMeta.h"

using namespace clang;
using namespace clang::meta;

static uint64_t sizeArg(ArrayRef<MetaArg> Args, unsigned I) {
  return Args[I].getInt().getZExtValue();
}

/// The text of the pointer argument \p P whose length is argument \p P + 1.
static bool readText(MetaContext &Ctx, ArrayRef<MetaArg> Args, unsigned P,
                     std::string &Out) {
  return Ctx.readString(P, sizeArg(Args, P + 1), Out);
}

static bool outOfRange(MetaContext &Ctx) {
  Ctx.fail(diag::note_meta_library_error) << "gtl::string: position out of range";
  return false;
}

static bool evaluateStringOp(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                             APValue &Result) {
  uint64_t Op = sizeArg(Args, 0), Pos = sizeArg(Args, 5), N = sizeArg(Args, 6);
  std::string A, R;
  if (Op != 2 && !readText(Ctx, Args, 1, A))
    return false;
  switch (Op) {
  case 0: { // splice
    std::string B;
    if (!readText(Ctx, Args, 3, B))
      return false;
    if (Pos > A.size() || N > A.size() - Pos)
      return outOfRange(Ctx);
    R.reserve(A.size() - N + B.size());
    R.append(A, 0, Pos).append(B).append(A, Pos + N, std::string::npos);
    break;
  }
  case 1: // substr
    if (Pos > A.size() || N > A.size() - Pos)
      return outOfRange(Ctx);
    R.assign(A, Pos, N);
    break;
  case 2: // fill
    R.assign(N, static_cast<char>(Pos));
    break;
  default:
    return Ctx.failUnsupported();
  }
  Result = Ctx.makeStaticString(R, Ctx.getResultType()->getPointeeType());
  return true;
}

static bool evaluateStringFind(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  std::string A, B;
  if (!readText(Ctx, Args, 1, A) || !readText(Ctx, Args, 3, B))
    return false;
  uint64_t Pos = sizeArg(Args, 5);
  StringRef SA(A);
  size_t Found;
  switch (sizeArg(Args, 0)) {
  case 0:
    Found = Pos > SA.size() ? StringRef::npos : SA.find(B, Pos);
    break;
  case 1: // The last match that starts at or before Pos.
    Found = StringRef::npos;
    if (B.size() <= SA.size())
      for (size_t I = std::min<uint64_t>(Pos, SA.size() - B.size()) + 1;
           I-- > 0;)
        if (SA.substr(I, B.size()) == B) {
          Found = I;
          break;
        }
    break;
  default:
    return Ctx.failUnsupported();
  }
  Result = Ctx.makeInt(Found == StringRef::npos ? uint64_t(-1) : Found);
  return true;
}

static bool evaluateStringCompare(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                  APValue &Result) {
  std::string A, B;
  if (!readText(Ctx, Args, 0, A) || !readText(Ctx, Args, 2, B))
    return false;
  int C = StringRef(A).compare(StringRef(B));
  Result = Ctx.makeInt(llvm::APSInt(llvm::APInt(32, uint64_t(int64_t(C)),
                                                /*isSigned=*/true),
                                    /*isUnsigned=*/false));
  return true;
}

bool meta::evaluateMetaStrings(unsigned BuiltinID, MetaContext &Ctx,
                               ArrayRef<MetaArg> Args, APValue &Result,
                               bool &Handled) {
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_string_op:
    Handled = true;
    return evaluateStringOp(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_string_find:
    Handled = true;
    return evaluateStringFind(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_string_compare:
    Handled = true;
    return evaluateStringCompare(Ctx, Args, Result);
  default:
    return false;
  }
}
