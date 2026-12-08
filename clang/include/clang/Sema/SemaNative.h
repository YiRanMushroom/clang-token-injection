//===--- SemaNative.h - Native compile-time code ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// Native compile-time code (token injection, recon/spec/behavior.md ch. 4):
/// the decorators native_consteval_as / native_consteval_implementation_as,
/// the body of a native_consteval function, and its calls: for each native
/// function (or specialization) needed, a translation unit is generated that
/// imports the module files of -fnative-module-file=, compiled and linked
/// with the libraries of -fnative-macro-lib= in the cache
/// (NativeBuildCache), loaded, and its entry called with the serialized
/// arguments (<meta>: __meta/native.h).
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMANATIVE_H
#define LLVM_CLANG_SEMA_SEMANATIVE_H

#include "clang/AST/Type.h"
#include "clang/Basic/LLVM.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Sema/NativeHelper.h"
#include "clang/Sema/Ownership.h"
#include "llvm/ADT/StringMap.h"
#include <memory>
#include <optional>
#include <string>

namespace clang {

class CallExpr;
class Decl;
class FunctionDecl;
class NativeBuildCache;
class Sema;
class TemplateDecl;

class SemaNative {
public:
  explicit SemaNative(Sema &S);
  ~SemaNative();

  /// TokenInjectionSema::nativeDecorate.
  bool decorate(bool Implementation, Decl *D, StringRef Name,
                SourceRange Site);

  /// TokenInjectionSema::nativeCall.
  bool call(const FunctionDecl *FD, StringRef In, std::string &Out,
            SourceLocation Loc);

  /// TokenInjectionSema::nativeTypeNamed.
  QualType typeNamed(StringRef Name);

  /// -fnative-calls=none or isolated: at the end of the translation unit, the
  /// note that calls are not run, at the first one, if there was one.
  void diagnoseNotRun();

  /// At the end of the translation unit (and when destroyed): the native
  /// code is no longer held. The helper ends; in this process, the libraries
  /// are released, and unloaded when another compilation needs other
  /// content of them. A later call loads them again, from what the files
  /// hold then.
  void release();

  /// Native code was to be run (a call reached the libraries).
  bool usedNativeCode() const { return UsedNative; }

private:
  SourceLocation NotRunLoc;
  bool UsedNative = false;
  /// The copies loaded (NativeBuildCache::loadCopy), in the order of
  /// -fnative-macro-lib=.
  std::vector<std::string> LoadedLibs;
  /// In this process: the set of copies held (the key of a process-wide
  /// table of loaded libraries), while held.
  std::optional<std::string> HeldLibs;

public:

  /// A call of __builtin_ti_native_ref: what replaces it.
  ExprResult checkRef(CallExpr *Call);

  /// The qualified name \p FD is known under in native code.
  static std::string knownName(const FunctionDecl *FD);

private:
  using EntryFn = int (*)(const char *, unsigned long long, char **,
                          unsigned long long *);
  using FreeFn = void (*)(char *);
  /// A generated entry and the function that frees its result buffer (in
  /// the C runtime that allocated it, which need not be the compiler's).
  struct Entry {
    EntryFn Call = nullptr;
    FreeFn Free = nullptr;
    /// -fnative-calls=isolated: the library in the helper (Call is null).
    std::optional<uint32_t> Handle;
    bool valid() const { return Call || Handle; }
  };
  /// -fnative-calls=isolated: calls run in clang-native-helper.
  bool isolated() const;
  /// \p Path made absolute against the compilation's working directory (its
  /// file system's: clangd's command directory), not this process's.
  std::string absolutePath(StringRef Path) const;
  std::string workingDir() const;
  /// The error for a failed request to the helper (\p Name: the native
  /// function called).
  void diagnoseHelperFailure(const NativeHelper::Failure &F, StringRef Name,
                             SourceLocation Loc);

  ExprResult buildBody(CallExpr *Call);
  /// The name a type is known under, as a string literal.
  ExprResult typeName(CallExpr *Call);
  /// std::meta::__native_types<T...>{} for the types T that cross: those of
  /// the complete specializations of std::meta::wire.
  ExprResult crossingTypes(CallExpr *Call);
  ExprResult findImplementation(CallExpr *Call, bool IsSpecialization);
  /// The template of the qualified name \p Name, or null.
  TemplateDecl *lookupTemplate(StringRef Name, SourceLocation Loc);
  std::string printType(QualType T) const;
  /// std::meta::__native_translation<T>::type where the native call is
  /// formed at \p Loc: what the native code reads a T as (4.2).
  QualType programTranslation(QualType T, SourceLocation Loc);
  /// The spelling, in the generated translation unit, of the type the
  /// native code has where the call has \p T.
  std::string nativeSpelling(QualType T, SourceLocation Loc);
  bool loadLibraries(SourceLocation Loc);
  bool nativeTarget(SourceLocation Loc, llvm::Triple &Triple,
                    std::string &Target,
                    bool &DebugRuntime);
  Entry getEntry(const std::string &Name, const std::string &Text,
                   std::function<bool(StringRef)> OnCompileError,
                   SourceLocation Loc);

  Sema &S;
  std::unique_ptr<NativeBuildCache> Cache;
  std::unique_ptr<NativeHelper> Helper;
  /// The MD5 of each native module file (part of the cache key).
  llvm::StringMap<std::string> ModuleFileHashes;
  /// err_native_helper_missing was given (once).
  bool HelperMissing = false;
  enum class LibState { NotLoaded, Loaded, Failed } Libs = LibState::NotLoaded;
  /// The entry of each generated translation unit loaded (by its text).
  llvm::StringMap<Entry> Entries;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMANATIVE_H
