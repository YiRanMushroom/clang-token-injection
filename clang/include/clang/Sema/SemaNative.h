//===--- SemaNative.h - Native compile-time code ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// Native compile-time code (token injection):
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

#include "clang/AST/APValue.h"
#include "clang/AST/DeclID.h"
#include "clang/AST/SemaProxy.h"
#include "clang/AST/Type.h"
#include "clang/Basic/LLVM.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Sema/NativeBuildCache.h"
#include "clang/Sema/NativeHelper.h"
#include "clang/Sema/Ownership.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include <memory>
#include <optional>
#include <string>

namespace clang {

class CallExpr;
class ClassTemplateSpecializationDecl;
class ConstantExpr;
class Decl;
class EnumConstantDecl;
class Expr;
class VarDecl;
class FunctionDecl;
class NativeBuildCache;
class Sema;
class TemplateArgumentListInfo;
class TemplateDecl;
struct PrintingPolicy;

class SemaNative {
public:
  /// The class std::meta::token_sequence, found once (null before <meta>
  /// declared it); whether \p T is it.
  CXXRecordDecl *tokenSequenceClass();
  bool isTokenSequence(QualType T);
  explicit SemaNative(Sema &S);
  ~SemaNative();

  /// TokenInjectionSema::nativeDecorate.
  bool decorate(bool Implementation, Decl *D, StringRef Name, SourceRange Site);

  /// TokenInjectionSema::nativeCall.
  bool call(const FunctionDecl *FD, StringRef In, std::string &Out,
            SourceLocation Loc, InjectionSource Source = {},
            const FunctionDecl *Caller = nullptr);
  /// TokenInjectionSema::nativeCallCaller: the caller of the function of the
  /// native call being made.
  const FunctionDecl *callCaller() const { return CallCaller; }

  /// TokenInjectionSema::nativeTypeNamed.
  QualType typeNamed(StringRef Name);

  /// The declarations of <meta> that the native calls of functions declared
  /// here use, in a translation unit that declares a native_consteval
  /// function (none otherwise): the functions of std::meta, which the native
  /// code's queries may call (native_query.h). A named module's file keeps
  /// them (also a reduced BMI, where nothing exported names them), so that an
  /// importer that does not include <meta> can make the calls.
  void libraryDecls(SmallVectorImpl<const NamedDecl *> &Decls);

  /// -fnative-calls=none or isolated: at the end of the translation unit, the
  /// note that calls are not run, at the first one, if there was one.
  void diagnoseNotRun();

  /// At the end of the translation unit (and when destroyed): the native
  /// code is no longer held. The helper ends; in this process, the libraries
  /// are released, and unloaded when another compilation needs other
  /// content of them. A later call loads them again, from what the files
  /// hold then.
  void release();

  /// At the first native declaration of the translation unit (decorate): what
  /// the first native call will need is built meanwhile
  /// (NativeBuildCache::prepare), with no diagnostic. A translation unit that
  /// meets no native code starts nothing.
  void prepare();

  /// Native code was to be run (a call reached the libraries).
  bool usedNativeCode() const { return UsedNative; }

  /// Diagnoses that the native library \p Lib did not load (\p Err: the
  /// loader's message), naming the library it needs that failed if known.
  void diagnoseLoadFailure(SourceLocation Loc, StringRef Lib, StringRef Err);

  /// \name std::meta::native, SemaNativeQuery.cpp
  ///@{
  /// Answers the query \p In (a serialized wire_data list) of the running
  /// native call: \p Out gets the encoded answer. The status: 0, or not 0
  /// when there is no answer at all (\p Out: the message).
  int answerQuery(StringRef In, std::string &Out);
  /// The state of answering one query (SemaNativeQuery.cpp).
  class DirectQuery;
  /// TokenInjectionSema::nativeHandle.
  uint64_t handleFor(const APValue &Reflection, bool ForNextCall);
  /// TokenInjectionSema::nativeReflection.
  bool reflectionFor(uint64_t Handle, APValue &Reflection);
  /// TokenInjectionSema::nativeLookup.
  bool lookup(const APValue &Scope, StringRef Name, const TokenSequence *Tokens,
              SourceLocation Loc, APValue &Result, std::string &Error);
  /// TokenInjectionSema::nativeDependsOn.
  void dependsOn(StringRef Path);
  ///@}

private:
  /// A native_consteval function (not an implementation) was declared here.
  bool DeclaresNativeCalls = false;

  SourceLocation NotRunLoc;
  bool UsedNative = false;
  /// The copies loaded (NativeBuildCache::loadCopy), in the order of
  /// -fnative-macro-lib=.
  std::vector<std::string> LoadedLibs;
  /// In this process: the set of copies held (the key of a process-wide
  /// table of loaded libraries), while held.
  std::optional<std::string> HeldLibs;

public:
  /// \name A module's own policy
  ///@{
  struct PolicyRequest {
    /// 0: in_process, 1: isolated.
    unsigned Policy;
    SourceLocation Loc;
  };
  /// request_execution_policy in the module interface being compiled.
  void requestPolicy(unsigned Policy, SourceLocation Loc);
  /// The request in the module file of \p Module (a.b or a.b:p), read.
  void importPolicy(StringRef Module, unsigned Policy, SourceLocation Loc);
  /// This module interface's own request: written to its module file.
  std::optional<PolicyRequest> OwnPolicy;
  ///@}

  /// A native call in a template that depends on
  /// no template parameter runs where the template is defined, and every
  /// instantiation uses its value. callsRun() is the number of native calls
  /// run in this thread so far, by which an evaluation tells it ran one; the
  /// values of such evaluations in templates are kept here.
  static uint64_t callsRun();
  /// Keeps \p CE's value (ConstantExpr::isNativeTemplateValue) if the
  /// evaluation that gave it, begun when callsRun() was \p CallsBefore, ran
  /// a native call in a template.
  static void noteTemplateValue(Sema &S, ConstantExpr *CE,
                                uint64_t CallsBefore);
  /// The same for the constant initializer of the templated variable \p Var:
  /// it becomes such a constant. Not an array, initialized by its list.
  static void noteTemplateInitializer(Sema &S, VarDecl *Var,
                                      uint64_t CallsBefore);
  /// The constant-initialization check of a variable that is not constexpr
  /// or constinit runs before the immediate invocations of its initializer
  /// are evaluated, and only tries, so a native call there is not a
  /// constant. Checks \p D again once they have their values, if their
  /// evaluation, begun when callsRun() was \p CallsBefore, ran a native
  /// call: `const int n = count("abc");` then has constant initialization.
  static void recheckConstantInitialization(Sema &S, Decl *D,
                                            uint64_t CallsBefore);

  /// An enumerator of a template whose value, computed by its first
  /// instantiation, ran a native call: the value, null if none. Of this
  /// compilation's instantiations and of those of the modules read.
  ConstantExpr *keptEnumerator(const EnumConstantDecl *Pattern);
  /// \p Inst, of the enumerator \p Pattern, computed it.
  void keepEnumerator(const EnumConstantDecl *Pattern,
                      const EnumConstantDecl *Inst);
  /// One of a module read (its record NATIVE_TEMPLATE_ENUMERATORS): read
  /// when an enumerator is first looked up.
  void importKeptEnumerator(GlobalDeclID Pattern, GlobalDeclID Inst);
  /// This compilation's, for its module file: [pattern, instantiation].
  SmallVector<std::pair<const EnumConstantDecl *, const EnumConstantDecl *>, 0>
      OwnKeptEnumerators;

  /// A call of __builtin_ti_native_ref: what replaces it.
  ExprResult checkRef(CallExpr *Call);

  /// The qualified name \p FD is known under in native code.
  static std::string knownName(const FunctionDecl *FD);

  /// This compilation's native implementations (@native_consteval_
  /// implementation): their known names go into the module file (record
  /// NATIVE_IMPLEMENTATIONS), by which the generated unit of a call declared
  /// outside any module imports the native version that has the function.
  SmallVector<const FunctionDecl *, 0> OwnImplementations;

private:
  /// The values of keptEnumerator, by the pattern's canonical declaration.
  llvm::DenseMap<const EnumConstantDecl *, ConstantExpr *> KeptEnumerators;
  SmallVector<std::pair<GlobalDeclID, GlobalDeclID>, 0> ImportedEnumerators;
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
  std::vector<std::string> libraryDirs() const;
  std::string workingDir() const;
  /// The error for a failed request to the helper (\p Name: the native
  /// function called).
  void diagnoseHelperFailure(const NativeHelper::Failure &F, StringRef Name,
                             SourceLocation Loc);

  ExprResult buildBody(CallExpr *Call);
  /// The name a type is known under, as a string literal.
  ExprResult typeName(CallExpr *Call);
  /// std::meta::__native_types<T...>{} for the types T that cross: those of
  /// the complete specializations of std::meta::wire. \p Which: 0 all of
  /// them; 1 those not in CrossingSnapshot; 2 those in it.
  ExprResult crossingTypes(CallExpr *Call, unsigned Which);
  /// The crossing types at __builtin_ti_native_ref(5), which a generated
  /// unit has right after its imports: the shared catch object of a set of
  /// imports catches them (Which 2), the unit the others (Which 1).
  llvm::SmallPtrSet<const Type *, 16> CrossingSnapshot;
  ExprResult findImplementation(CallExpr *Call, bool IsSpecialization);
  bool implementationTemplateArgs(CallExpr *Call,
                                  TemplateArgumentListInfo &TArgs);
  bool implementationsNamed(StringRef Name, bool IsSpecialization,
                            SourceLocation Loc,
                            SmallVectorImpl<FunctionDecl *> &Found);
  FunctionDecl *
  implementationSpecialization(FunctionDecl *FD,
                               const TemplateArgumentListInfo &TArgs,
                               QualType Want, SourceLocation Loc);
  /// The template of the qualified name \p Name, or null.
  TemplateDecl *lookupTemplate(StringRef Name, SourceLocation Loc);
  /// \p T by the names its types are known under. \p Native: as the native
  /// code has it, the reflection types as their native counterparts wherever
  /// they occur (std::vector<::std::meta::native::info>).
  std::string printType(QualType T, bool Native = false);
  /// \p FT with \p Declarator ("" or "(*)") before its parameters.
  std::string printFunctionType(const FunctionProtoType *FT,
                                StringRef Declarator, bool Native);
  std::string printSpecialization(const ClassTemplateSpecializationDecl *Spec,
                                  const PrintingPolicy &P, bool Native);
  /// std::meta::__native_translation<T>::type where the native call is
  /// formed at \p Loc: what the native code reads a T as.
  QualType programTranslation(QualType T, SourceLocation Loc);
  /// The spelling, in the generated translation unit, of the type the
  /// native code has where the call has \p T.
  std::string nativeSpelling(QualType T, SourceLocation Loc);
  /// Loads the libraries of -fnative-macro-lib=, from their copies in the
  /// cache, in the helper or in this process.
  bool loadLibraries(SourceLocation Loc);
  bool loadLibrariesInHelper(SourceLocation Loc, ArrayRef<std::string> Given,
                             ArrayRef<std::string> Copies);
  bool loadLibrariesInProcess(SourceLocation Loc, ArrayRef<std::string> Given,
                              ArrayRef<std::string> Copies);
  /// \p Quiet: false without a diagnostic.
  bool nativeTarget(SourceLocation Loc, llvm::Triple &Triple,
                    std::string &Target, bool &DebugRuntime,
                    bool Quiet = false);
  bool moduleFilesTarget(SourceLocation Loc, std::string &Triple, bool Quiet);
  bool moduleFilesRuntime(SourceLocation Loc, bool &DebugRuntime, bool Quiet);
  /// The settings every native build of this compilation shares: the cache,
  /// the target, the language options, the program's other options when
  /// built for its target, -Xnative arguments.
  bool nativeSettings(SourceLocation Loc, NativeBuildCache::Settings &Set,
                      bool Quiet = false);
  /// Creates Cache with the settings of this compilation; \p Quiet: false
  /// without a diagnostic.
  bool makeCache(SourceLocation Loc, bool Quiet);

  /// \name std::meta::native
  ///@{
  /// The values of one native call, by handle. A handle names the call,
  /// the value's identity (equal values share it: native code compares and
  /// hashes only that) and the value itself (a type with the spelling it
  /// was reflected with, which loads back).
  struct QueryFrame {
    QueryFrame() {}
    uint32_t Generation = 0;
    /// The values, and the number of the identity of each.
    std::vector<APValue> Handles;
    std::vector<uint32_t> IdentityOf;
    uint32_t Identities = 0;
    /// The first value of each identity but token sequences', by the hash
    /// of the identity.
    llvm::DenseMap<unsigned, llvm::SmallVector<
                                 std::pair<llvm::FoldingSetNodeID, size_t>, 1>>
        ByHash;
    /// Each reflection given a handle, by kind and operand.
    llvm::DenseMap<std::pair<unsigned, const void *>, size_t> ByValue;
    /// The place of the native call.
    SourceLocation Loc;
    /// What the evaluation that made the call evaluates (a consteval block,
    /// a decorator run): the queries are evaluated as part of it.
    InjectionSource Source;
    uint64_t add(const APValue &R);
    size_t push(const APValue &R, uint32_t Identity);
    uint64_t handleOf(size_t Value) const;
  };
  /// The running native calls, innermost last.
  std::vector<QueryFrame> Frames;
  /// The handles of the arguments of the next native call.
  std::optional<QueryFrame> Pending;
  /// The native call that ended last (its result is read after it ended).
  std::optional<QueryFrame> Ended;
  uint32_t NextGeneration = 1;
  /// Where the native::exception that left the last call points.
  APValue LastWhere;
  /// The placeholder argument of each type of a direct query.
  llvm::DenseMap<void *, Expr *> Placeholders;
  bool answerLibraryValue(StringRef In, std::string &Out);
  const APValue *reflectionOf(uint64_t Handle) const;
  void beginCallFrame();
  void endCallFrame();
  /// In-process calls: this compiler answers the queries of native code
  /// (the executable's host table, NativeHost.h).
  static void installInProcessHost();
  /// The SemaNative answering this thread's queries; returns the previous.
  static SemaNative *exchangeActive(SemaNative *N);
  /// The in-process call running in this thread, if any: native code that
  /// ends the process (exit) ends the compilation with an error there.
  struct RunningCall {
    std::string Name;
    SourceLocation Loc;
  };
  std::optional<RunningCall> Running;
  /// Registered with atexit by installInProcessHost.
  static void onExit();
  ///@}

  Sema &S;
  std::unique_ptr<NativeBuildCache> Cache;
  std::unique_ptr<NativeHelper> Helper;
  /// The MD5 of each native module file (part of the cache key).
  llvm::StringMap<std::string> ModuleFileHashes;
  /// err_native_helper_missing was given (once).
  bool HelperMissing = false;
  CXXRecordDecl *TokenSequenceClass = nullptr;
  /// The generated units of one native call (SemaNative.cpp).
  class CallUnit;
  /// call() without the notes of noteOutOfDate.
  bool runCall(const FunctionDecl *FD, StringRef In, std::string &Out,
               SourceLocation Loc, InjectionSource Source);
  const FunctionDecl *CallCaller = nullptr;
  /// After a failed call: the native module files that are out of date, and
  /// the module of \p FD if no native module file of it was given.
  void noteOutOfDate(const FunctionDecl *FD, SourceLocation Loc);
  /// The native library of the module that owns \p FD is missing
  /// or older than the module's source (its native module file is older than
  /// an input): reported at \p Loc, the call is not run.
  bool diagnoseOutOfDate(const FunctionDecl *FD, SourceLocation Loc);
  /// What noteOutOfDate said (files; ":" and a module name).
  llvm::StringSet<> NotedOutOfDate;
  /// The libraries, in this process ([0]) and in the helper ([1]).
  enum class LibState { NotLoaded, Loaded, Failed };
  LibState Libs[2] = {LibState::NotLoaded, LibState::NotLoaded};
  /// The requests known, by the module's primary interface name; false
  /// after a diagnostic of two different ones.
  llvm::StringMap<PolicyRequest> Policies;
  bool addPolicy(StringRef Owner, PolicyRequest R);
  /// The modules warn_native_policy_not_granted was given for.
  llvm::StringSet<> NotGranted;
  /// The call being run runs in the helper (isolated()).
  bool CallIsolated = false;
  /// The entry of each generated translation unit loaded (by its text).
  llvm::StringMap<Entry> Entries;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMANATIVE_H
