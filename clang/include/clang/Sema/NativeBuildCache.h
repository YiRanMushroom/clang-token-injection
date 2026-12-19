//===--- NativeBuildCache.h - Native code built from source -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// The one place that finds or builds native code from source (token
/// injection): objects and shared libraries in a two-level content-addressed
/// cache shared by every translation unit and project:
///
///   <cache>/manifest/<source key>  one line per object built from that
///                                  source: object key, then each included
///                                  header and its content hash (tab
///                                  separated)
///   <cache>/obj/<object key>.o     objects
///   <cache>/obj/<object key>.pcm   the module files of module interface
///                                  units (built with their objects)
///   <cache>/lib/<library key>.so   libraries (.dll on Windows)
///   <cache>/lock/<key>.lock        a build in progress (created exclusively;
///                                  older than ten minutes: taken over)
///   <cache>/tmp/                   files being written, renamed into place
///
///   source key  = md5(compiler identity, compile options, source content)
///   object key  = md5(source key, every included header and its content)
///   library key = md5(compiler identity, sorted object keys, link options)
///
/// Each md5 hashes its pieces each followed by a NUL byte; an option list is
/// hashed as its words each followed by '\n'. Keys never involve the
/// translation unit or the path of a source.
///
/// The compiler compiles and links with its own executable as the driver.
/// The entry points are object-granular: later users (one object per
/// template instantiation, generated translation units) add objects to the
/// same cache and link libraries from them.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_NATIVEBUILDCACHE_H
#define LLVM_CLANG_SEMA_NATIVEBUILDCACHE_H

#include "clang/Basic/LLVM.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/TargetParser/Triple.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace clang {

class DiagnosticsEngine;
class NativeUnitBuilder;
class PreprocessorOptions;

class NativeBuildCache {
public:
  /// How native code is built (the cache directory from -fnative-cache=).
  struct Settings;
  /// The target the native code is built for (Settings::Target, else the
  /// compiler's own).
  static llvm::Triple nativeTriple(const Settings &S);
  struct Settings {
    /// The cache directory; empty: the default ($XDG_CACHE_HOME/gcpp-native,
    /// else ~/.cache/gcpp-native; %LOCALAPPDATA%\gcpp-native on Windows).
    std::string CacheDir;
    /// Options of the compiler's own command line that every native compile
    /// and link gets too and that are part of the keys (include and library
    /// directories, toolchain, sysroot).
    std::vector<std::string> PassThrough;
    /// Options that only compiles get (where headers are found); part of
    /// the keys.
    std::vector<std::string> CompileOptions;
    /// The target the native code is built for; empty: the compiler's own.
    /// Given as --target= unless PassThrough names one itself.
    std::string Target;
    /// For the MSVC target: the debug DLL runtime (/MDd), else the release
    /// one (/MD), as the module files are built.
    bool DebugRuntime = false;
    /// -Xnative arguments: last on every compile and link; part of the keys.
    std::vector<std::string> Extra;
    /// Diagnostic format options: given to the native compiler so that its
    /// diagnostics, shown in ours, look the same; not part of any key.
    std::vector<std::string> DiagnosticOptions;
    /// At most this many compiles at once; 0: the number of processors.
    unsigned Jobs = 0;
    /// Report cache hits and builds as remarks.
    bool Verbose = false;
    /// The working directory of the compilation (its file system's, as
    /// clangd sets it for each command): relative paths are taken from it,
    /// not from this process's; empty: this process's.
    std::string WorkingDir;
  };

  /// One native translation unit to build: a file, or (seam for generated
  /// code, e.g. template instantiations) the text of a translation unit, then
  /// \c Name only names it in diagnostics.
  struct Source {
    std::string Name;
    std::optional<std::string> Text;
    /// Given the line of the first error a compile of it that failed
    /// reported in it (0: none there): true if it reported the error itself
    /// (in place of "does not compile").
    std::function<bool(unsigned ErrorLine)> OnCompileError = {};
    /// Code the compiler generated (Name names the function it calls), not a
    /// file of the user's.
    bool Generated = false;
    /// For diagnostics: "the native source 'Name'", or "the native code
    /// generated for 'Name'".
    std::string describe() const {
      return (Generated ? "the native code generated for '"
                        : "native source '") +
             Name + "'";
    }
    /// The language it is compiled as (-x), if not the one of its name.
    std::string Language = {};
    /// A module interface unit: its module file is built and kept too
    /// (Object::ModuleFile).
    bool ModuleInterface = false;
    /// Headers the source includes first (#include lines), the same for many
    /// sources: they are precompiled once (a precompiled header in the
    /// cache, keyed like an object) and the source is compiled with it.
    /// Only a speed-up: the source still includes them itself, and when the
    /// precompiled header cannot be built or the source does not compile
    /// with it, the source is compiled without it.
    std::string Prelude = {};
  };

  /// An object in the cache.
  struct Object {
    std::string Key;
    std::string Path;
    /// For a module interface unit: its module file, next to the object.
    std::string ModuleFile;
    /// The headers it included, each with its content hash (from the depfile
    /// of its compile, or the manifest line of a cache hit).
    std::vector<std::pair<std::string, std::string>> Headers;
    /// md5 of the header set (each header and its content hash): equal for
    /// translation units that saw the same native headers.
    std::string HeaderSetHash;
  };

  NativeBuildCache(DiagnosticsEngine &Diags, Settings S);
  /// Waits for a precompiled header being built (prepare()).
  ~NativeBuildCache();

  /// Starts building, on another thread, the precompiled header of the
  /// prelude \p Prelude (Source::Prelude), unless it is in the cache;
  /// nothing is reported. The first buildObjects() that needs it waits for
  /// it. (The header is built without the module files of a compile.)
  void prepare(StringRef Prelude);

  /// The settings of a compilation's preprocessor options.
  static Settings settingsFor(const PreprocessorOptions &PPOpts);

  /// Find or build, in the cache, the object of every source of \p Sources
  /// compiled with \p Options (white-space separated words; '...' and "..."
  /// group), several at once; \p Objects gets them in the order of
  /// \p Sources (an empty Key for one that failed). Concurrent compilers
  /// share one build of a source. False after an error at \p Loc.
  bool buildObjects(SourceLocation Loc, ArrayRef<Source> Sources,
                    StringRef Options, std::vector<Object> &Objects);

  /// Find or link, in the cache, the shared library of \p Objects linked with
  /// \p Options: its path, or "" after an error at \p Loc. A library path is
  /// content-addressed, so a changed library has a new path and a loaded one
  /// is never replaced. \p Minimal (a generated unit, ELF hosts): only the
  /// objects and the C runtime's start files are linked, without library
  /// search or default libraries, and by the linker itself (the command the
  /// driver gives, computed once): its undefined symbols are those of the
  /// libraries already loaded when it is loaded (\p Options is not used).
  std::string buildLibrary(SourceLocation Loc, ArrayRef<Object> Objects,
                           StringRef Options, bool Minimal = false);

  /// The options that link a library of the native code with the user's
  /// library \p Lib (-fnative-macro-lib=): its path and a run path on ELF
  /// hosts; on Windows, where a DLL cannot leave a symbol to be found when
  /// it is loaded and a DLL is not linked with directly, an import library
  /// made in the cache from the exports of \p Lib. "" after an error at
  /// \p Loc.
  std::string linkOptionsFor(SourceLocation Loc, StringRef Lib);

  /// The copy of the user's library \p Lib (-fnative-macro-lib=) that is
  /// loaded: in a directory of the cache named by the hash of its content,
  /// under its own file name (a library that needs it names it so). No
  /// process holds the file the build writes, and a rebuilt library is a new
  /// file, never one already loaded. Copies no process has used for a while
  /// are removed when a new one is made (on Windows, one that is loaded
  /// cannot be). "" after an error, with the reason in \p Err.
  std::string loadCopy(StringRef Lib, std::string &Err);

  /// The library of the files \p Sources compiled and linked with
  /// \p Options: its path, or ""
  /// after an error at \p Loc.
  std::string buildSourceLibrary(SourceLocation Loc,
                                 ArrayRef<std::string> Sources,
                                 StringRef Options);

private:
  std::string contentHash(StringRef Path);
  std::string importLibrary(SourceLocation Loc, StringRef Dll);
  /// Removes the copies of loadCopy() not used for a while, but \p Keep.
  void sweepLoadCopies(StringRef Keep);
  /// \p Ext: the suffix of the object's file (".o", ".pch").
  bool lookupObject(StringRef SourceKey, Object &Out, StringRef Ext = ".o");
  /// The options of every compile of buildObjects() with \p Options.
  std::vector<std::string> compileOptions(StringRef Options) const;
  /// The precompiled header of \p Prelude compiled with \p Opts, found or
  /// built (Source::Prelude); nothing is reported. Not thread-safe: called
  /// by one thread at a time (the preparing thread is joined first).
  bool buildPrelude(StringRef Prelude, ArrayRef<std::string> Opts, Object &Out);
  /// Joins the thread of prepare(), if any.
  void finishPrepare();
  /// A compile that failed: the line of its first error in its source (0:
  /// none there), and its output.
  struct Failure {
    unsigned ErrorLine = 0;
    std::string Output;
  };
  /// A compile of \p SourceKey that failed, while its inputs \p Deps are
  /// unchanged.
  void recordFailure(StringRef SourceKey, ArrayRef<std::string> Deps,
                     const Failure &F);
  bool lookupFailure(StringRef SourceKey, Failure &F);
  void reportCompileError(SourceLocation Loc, const Source &Src,
                          const Failure &F);
  std::string recordObject(StringRef SourceKey, ArrayRef<std::string> Deps,
                           Object &Out);
  std::vector<std::string> baseOptions(bool Link) const;

public:
  /// Libraries of generated units are linked minimally (buildLibrary).
  bool minimalLinks() const;

private:
  /// The sources of one buildObjects() call (NativeBuildCache.cpp).
  struct Batch;
  /// Whether this program can build native code; false after an error at
  /// \p Loc for the compile of \p Compiled, or for a link (null).
  bool checkBuilder(SourceLocation Loc, const Source *Compiled);
  /// Compiles the precompiled header of \p Prelude under \p Key (its lock
  /// held).
  bool compilePrelude(StringRef Prelude, ArrayRef<std::string> Opts,
                      const std::string &Key, Object &Out);
  /// Links \p Objects with \p Opts into \p Lib, of the key \p Key.
  bool linkLibrary(SourceLocation Loc, ArrayRef<Object> Objects,
                   ArrayRef<std::string> Opts, const std::string &Key,
                   const std::string &Lib);

  DiagnosticsEngine &Diags;
  Settings S;
  /// \p P made absolute against Settings::WorkingDir.
  void makeAbsolute(SmallVectorImpl<char> &P) const;
  std::string Root;
  std::string Driver;
  /// Runs the builds (NativeUnitBuilderRegistry); none in a program that
  /// does not link clangNativeBuild.
  std::shared_ptr<NativeUnitBuilder> Builder;
  std::string Identity;
  /// The content hashes of files, computed once per compilation ("" for a
  /// file that cannot be read).
  llvm::StringMap<std::string> ContentHashes;
  /// The thread of prepare(), while it runs or until it is joined.
  std::thread Preparing;
  /// The cache object of that thread.
  std::shared_ptr<NativeBuildCache> Preparer;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_NATIVEBUILDCACHE_H
