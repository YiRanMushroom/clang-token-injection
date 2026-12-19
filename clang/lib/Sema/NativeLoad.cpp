//===--- NativeLoad.cpp - Loading a library of native code ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/NativeLoad.h"
#include "clang/Sema/NativeHost.h"
#include <map>
#include <vector>
#ifndef _WIN32
#include <dlfcn.h>
#endif
#if defined(__linux__)
#include <link.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#ifdef _WIN32
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/Windows/WindowsSupport.h"
#include <mutex>
#include <psapi.h>
#include <windows.h>
#endif

#ifndef _WIN32
/// The references loadNativeLibrary keeps, by the library's handle. Never
/// destroyed: they outlive the process's exit.
static std::map<void *, void *> &ownReferences() {
  static auto *Own = new std::map<void *, void *>;
  return *Own;
}
#endif

llvm::sys::DynamicLibrary
clang::loadNativeLibrary(const std::string &Path,
                         llvm::ArrayRef<std::string> Dirs, std::string *Err) {
#ifdef _WIN32
  // The DLL directories are the process's: one load at a time adds its own
  // and removes them after (clangd compiles with different ones at once).
  static std::mutex M;
  std::lock_guard<std::mutex> Lock(M);
  std::vector<DLL_DIRECTORY_COOKIE> Cookies;
  for (const std::string &D : Dirs) {
    std::wstring W;
    if (llvm::ConvertUTF8toWide(D, W))
      if (DLL_DIRECTORY_COOKIE C = AddDllDirectory(W.c_str()))
        Cookies.push_back(C);
  }
  std::wstring W;
  HMODULE H = nullptr;
  if (llvm::ConvertUTF8toWide(Path, W))
    H = LoadLibraryExW(W.c_str(), nullptr,
                       LOAD_LIBRARY_SEARCH_DEFAULT_DIRS |
                           LOAD_LIBRARY_SEARCH_USER_DIRS);
  if (!H)
    llvm::MakeErrMsg(Err, Path + ": Can't open");
  for (DLL_DIRECTORY_COOKIE C : Cookies)
    RemoveDllDirectory(C);
  if (!H)
    return llvm::sys::DynamicLibrary();
  return llvm::sys::DynamicLibrary(H);
#else
  (void)Dirs;
  llvm::sys::DynamicLibrary DL =
      llvm::sys::DynamicLibrary::getLibrary(Path.c_str(), Err);
  // A reference of its own, which only unloadNativeLibrary gives back: the
  // handles of llvm::sys::DynamicLibrary are closed at exit.
  if (DL.isValid())
    if (void *Own = ::dlopen(Path.c_str(), RTLD_LAZY | RTLD_NOLOAD))
      ownReferences()[DL.getOSSpecificHandle()] = Own;
  return DL;
#endif
}

void clang::unloadNativeLibrary(llvm::sys::DynamicLibrary &Lib) {
#ifndef _WIN32
  auto &Own = ownReferences();
  auto It = Own.find(Lib.getOSSpecificHandle());
  if (It != Own.end()) {
    ::dlclose(It->second);
    Own.erase(It);
  }
#endif
  llvm::sys::DynamicLibrary::closeLibrary(Lib);
}

/// The symbol \p Name of the executable (elsewhere than on Windows, of any
/// library loaded globally too).
static void *executableSymbol(const char *Name) {
#ifdef _WIN32
  return reinterpret_cast<void *>(
      ::GetProcAddress(::GetModuleHandleW(nullptr), Name));
#else
  return ::dlsym(RTLD_DEFAULT, Name);
#endif
}

/// The symbol \p Name of the first other loaded module that has it.
static void *loadedModuleSymbol(const char *Name) {
  void *Sym = nullptr;
#ifdef _WIN32
  // The loaded modules, the executable first.
  std::vector<HMODULE> M(64);
  DWORD Need = 0;
  while (::K32EnumProcessModules(::GetCurrentProcess(), M.data(),
                                 DWORD(M.size() * sizeof(HMODULE)), &Need) &&
         Need > M.size() * sizeof(HMODULE))
    M.resize(Need / sizeof(HMODULE));
  for (size_t I = 1, N = Need / sizeof(HMODULE); I < N && I < M.size() && !Sym;
       ++I)
    Sym = reinterpret_cast<void *>(::GetProcAddress(M[I], Name));
#elif defined(__linux__)
  struct Search {
    const char *Name;
    void *Sym;
  } S{Name, nullptr};
  ::dl_iterate_phdr(
      [](dl_phdr_info *Info, size_t, void *Data) {
        // The executable has no name; its table was looked for before.
        if (!*Info->dlpi_name)
          return 0;
        void *H = ::dlopen(Info->dlpi_name, RTLD_LAZY | RTLD_NOLOAD);
        if (!H)
          return 0;
        auto *S = static_cast<Search *>(Data);
        S->Sym = ::dlsym(H, S->Name);
        ::dlclose(H);
        return S->Sym ? 1 : 0;
      },
      &S);
  Sym = S.Sym;
#elif defined(__APPLE__)
  for (uint32_t I = 1, N = ::_dyld_image_count(); I < N && !Sym; ++I)
    if (void *H =
            ::dlopen(::_dyld_get_image_name(I), RTLD_LAZY | RTLD_NOLOAD)) {
      Sym = ::dlsym(H, Name);
      ::dlclose(H);
    }
#endif
  return Sym;
}

clang::native_host::Table *clang::native_host::find() {
  // The order of NativeHost.h, which native_query.h's __find_host follows.
  static constexpr const char *Name = "__gcpp_native_host";
  void *Sym = executableSymbol(Name);
  if (!Sym)
    Sym = loadedModuleSymbol(Name);
  using GetFn = Table *(*)();
  return Sym ? reinterpret_cast<GetFn>(Sym)() : nullptr;
}

std::string clang::native_host::compilerModulePath() {
#ifdef _WIN32
  HMODULE M = nullptr;
  if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&compilerModulePath), &M))
    return "";
  std::vector<wchar_t> Buf(32768);
  DWORD N = ::GetModuleFileNameW(M, Buf.data(), DWORD(Buf.size()));
  std::string Path;
  if (N == 0 || N == Buf.size() ||
      !llvm::convertWideToUTF8(std::wstring(Buf.data(), N), Path))
    return "";
  return Path;
#else
  Dl_info I;
  if (!::dladdr(reinterpret_cast<void *>(&compilerModulePath), &I) ||
      !I.dli_fname)
    return "";
  return I.dli_fname;
#endif
}
