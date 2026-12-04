//===--- NativeMacroLibraries.h - Native macro libraries --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// The shared libraries of native metafunctions (std::meta::native_call) that
/// one compilation loads (token injection): given by path
/// (-fnative-macro-lib=) or by name (searched in the -fnative-macro-path=
/// directories, and for a module's requirement in the directory of the module
/// file too), and the library built from the -fnative-source= files
/// (NativeBuildCache). Each file is loaded once and never unloaded or
/// replaced; symbols are looked up in load order. Several libraries may
/// depend on each other (a library linked against another that is loaded
/// already reuses it); a built library has a content-addressed path, so a
/// changed one is a new file, never a reload.
///
/// Host independence: libraries are opened only through
/// llvm::sys::DynamicLibrary, always with a path found here (never a bare
/// name, so the host's own library search does not apply), and a library name
/// maps to file names in one place, hostFileNames(). A library calls back into
/// the compiler only through the tin_api table it is passed, never through
/// exported compiler symbols.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_NATIVEMACROLIBRARIES_H
#define LLVM_CLANG_SEMA_NATIVEMACROLIBRARIES_H

#include "clang/AST/TokenInjectionSema.h"
#include "clang/Basic/LLVM.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/DynamicLibrary.h"
#include <memory>
#include <string>
#include <vector>

namespace clang {

class NativeBuildCache;

class ASTContext;
class FunctionDecl;
class Preprocessor;
class TokenSequence;

class NativeMacroLibraries {
public:
  struct Library {
    /// The file as it was found (native separators).
    std::string Path;
    llvm::sys::DynamicLibrary Handle;
  };

  explicit NativeMacroLibraries(Preprocessor &PP);
  ~NativeMacroLibraries();

  /// The file names a library called \p Name has on the host, in the order
  /// they are probed in each directory: lib<name>.so (ELF), lib<name>.dylib
  /// (Darwin), <name>.dll then lib<name>.dll (Windows; the second is what
  /// MinGW toolchains make). The library runs in the compiler's process, so
  /// the host decides, not the target.
  static SmallVector<std::string, 2> hostFileNames(StringRef Name);

  /// A library name: not empty and without '/' or '\' (on every host, so that
  /// a name means the same everywhere).
  static bool isValidName(StringRef Name);

  /// A path rather than a library name: absolute, or containing a directory
  /// separator of the host ('/'; on Windows also '\').
  static bool isPath(StringRef Name);

  /// Load the -fnative-macro-lib= libraries, in command-line order, then the
  /// library built from the -fnative-source= files (found in or added to the
  /// native build cache), the first time this is called. Diagnoses at \p Loc.
  /// False if any failed to load or build (also on later calls).
  bool loadCommandLineLibraries(SourceLocation Loc);

  /// Whether building the -fnative-source= library failed (reported once,
  /// where it was built; native calls then fail without another error).
  bool sourceLibraryFailed() const { return SourceLibraryFailed; }

  /// The native build cache of this compilation: the one place that finds
  /// or builds native objects and libraries from source.
  NativeBuildCache &buildCache();

  /// Load a library built in the native build cache (by its path); once per
  /// file, never replacing a loaded one. Diagnoses at \p Loc.
  bool loadBuiltLibrary(StringRef Path, SourceLocation Loc) {
    return load(Path, Loc);
  }

  /// Find the library \p Name and load it. A library name is searched in the
  /// -fnative-macro-path= directories, then in \p ExtraDirs (an empty one is
  /// the current directory), once per name: later calls give the first
  /// result. A path (isPath) names the file itself: an absolute one is used
  /// as given; a relative one is resolved like #include "...": in the
  /// directory of the file containing \p Loc, then in the same directories
  /// as a name (REF-I12). Diagnoses at \p Loc: not a library name, not found
  /// (with the directories searched), cannot be loaded. \p ModuleName names
  /// the module that requires the library (an imported module file; empty
  /// for a requirement of this translation unit or of a PCH) for the
  /// diagnostics. On success, \p File (if given) receives the absolute path
  /// of the file found.
  bool requireLibrary(StringRef Name, SourceLocation Loc,
                      ArrayRef<std::string> ExtraDirs = {},
                      StringRef ModuleName = {}, std::string *File = nullptr);

  /// A requirement of this translation unit (std::meta::require_native_library,
  /// the test client): requireLibrary() without extra directories, and on
  /// success record it for the module file or PCH this translation unit
  /// writes: a name as written, a path as the absolute path of the file found
  /// (an importer must not resolve it against its own location).
  bool requireForTU(StringRef Name, SourceLocation Loc);

  /// The names (and absolute paths) this translation unit required, in order,
  /// each once (not those of its imports).
  ArrayRef<std::string> requiredByTU() const { return RequiredByTU; }

  /// The address of \p Symbol in the first loaded library that defines it,
  /// or null.
  void *lookup(StringRef Symbol) const;

  ArrayRef<Library> libraries() const { return Libraries; }

  /// Whether native calls (std::meta::native_call) are allowed: with
  /// -fnative-call (implied by -fnative-macro-lib= and -fnative-macro-path=),
  /// or once a library is loaded, which a module import does without any
  /// flag (NativeCall is a benign language option).
  bool callsEnabled() const;

  /// The symbol of \p FD in a library: the plain name for extern "C" (so that
  /// a library made by another compiler or language can be used), the
  /// mangled name of the target ABI otherwise. The one symbol name of a
  /// function, also of each specialization of a function template whether it
  /// is explicitly instantiated in a native source or generated: nothing
  /// else forms native symbol names.
  static std::string symbolName(ASTContext &Ctx, const FunctionDecl *FD);

  /// Load the command-line libraries (each that cannot be loaded is an
  /// error, once) and find \p FD in the loaded libraries; null after a
  /// diagnostic at \p Loc (no library is loaded, the symbol is not defined).
  /// \p Caller names what calls, quoted ("'native_call'").
  void *findFunction(ASTContext &Ctx, const FunctionDecl *FD,
                     StringRef Caller, SourceLocation Loc);

  /// One call of the native function \p FD, of interface \p I, for
  /// std::meta::native_call at \p Loc (TokenInjectionSema::nativeCall): the
  /// text interface with \p Text, the structured one with \p Args, whose
  /// reflection questions \p Queries answers. Errors are reported at \p Loc.
  NativeCallResult call(ASTContext &Ctx, const FunctionDecl *FD,
                        NativeInterface I, const TokenSequence *Args,
                        StringRef Text, SourceLocation Loc,
                        NativeReflectionQueries *Queries);

private:
  /// Open \p Path, once per file (by real path), and add it to the dependency
  /// output.
  bool load(StringRef Path, SourceLocation Loc, StringRef ModuleName = {});

  Preprocessor &PP;
  std::vector<Library> Libraries;
  /// Whether each file opened (by real path), each name required, loaded.
  llvm::StringMap<bool> LoadedFiles;
  llvm::StringMap<bool> RequiredNames;
  std::vector<std::string> RequiredByTU;
  enum class CommandLineState { NotLoaded, Loaded, Failed };
  CommandLineState CommandLine = CommandLineState::NotLoaded;
  /// The library built from -fnative-source= (empty: none).
  std::string SourceLibrary;
  bool SourceLibraryFailed = false;
  std::unique_ptr<NativeBuildCache> BuildCache;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_NATIVEMACROLIBRARIES_H
