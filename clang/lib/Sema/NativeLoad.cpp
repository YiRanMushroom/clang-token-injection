//===--- NativeLoad.cpp - Loading a library of native code ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/NativeLoad.h"
#include "clang/Sema/NativeHost.h"
#ifndef _WIN32
#include <dlfcn.h>
#endif
#ifdef _WIN32
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/Windows/WindowsSupport.h"
#include <mutex>
#include <windows.h>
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
  return llvm::sys::DynamicLibrary::getLibrary(Path.c_str(), Err);
#endif
}

clang::native_host::Table *clang::native_host::find() {
  using GetFn = Table *(*)();
#ifdef _WIN32
  auto Get = reinterpret_cast<GetFn>(reinterpret_cast<void *>(
      ::GetProcAddress(::GetModuleHandleW(nullptr), "__gcpp_native_host")));
#else
  auto Get =
      reinterpret_cast<GetFn>(::dlsym(RTLD_DEFAULT, "__gcpp_native_host"));
#endif
  return Get ? Get() : nullptr;
}
