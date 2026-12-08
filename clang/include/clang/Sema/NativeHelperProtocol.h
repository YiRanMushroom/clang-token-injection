//===--- NativeHelperProtocol.h - Native calls in a separate process ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The messages between the compiler (or clangd) and clang-native-helper,
// which runs native compile-time code for -fnative-calls=isolated: over the
// helper's standard input and output, each message is one byte of kind, an
// 8-byte little-endian length, then that many bytes.
//
// Requests:
//   'L' path         load the shared library (permanently); reply 'K' with a
//                    4-byte handle, or 'E' with the loader's message
//   'C' handle input call __tin_native_entry of the library with the handle;
//                    reply 'R' with the 4-byte status and the entry's output
//                    (freed in the helper by __tin_native_free)
//   'Q'              quit
//
// During a call, native code may ask the compiler (std::meta::native, 4.4):
// the helper sends 'A' with the query and waits for 'V' with the 4-byte
// status and the answer. While it waits it serves requests ('L', 'C'): the
// compiler may run another native call while answering.
//
// Header-only and free of LLVM: the helper and the compiler both use it.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_NATIVEHELPERPROTOCOL_H
#define LLVM_CLANG_SEMA_NATIVEHELPERPROTOCOL_H

#include <cstdint>
#include <string>

namespace clang {
namespace native_helper {

enum : char {
  Load = 'L',
  Call = 'C',
  Quit = 'Q',
  Loaded = 'K',
  Error = 'E',
  Result = 'R',
  Ask = 'A',
  Answer = 'V',
};

inline void putU32(std::string &S, uint32_t V) {
  for (int I = 0; I != 4; ++I)
    S += char((V >> (8 * I)) & 0xff);
}

inline uint32_t getU32(const std::string &S, size_t At) {
  uint32_t V = 0;
  for (int I = 0; I != 4 && At + I < S.size(); ++I)
    V |= uint32_t((unsigned char)S[At + I]) << (8 * I);
  return V;
}

/// The bytes of a message.
inline std::string frame(char Kind, const std::string &Payload) {
  std::string S(1, Kind);
  uint64_t N = Payload.size();
  for (int I = 0; I != 8; ++I)
    S += char((N >> (8 * I)) & 0xff);
  return S + Payload;
}

/// Reads one message with \p ReadAll (reads exactly that many bytes, false
/// at the end of input or on an error).
template <class ReadFn>
bool readMessage(ReadFn ReadAll, char &Kind, std::string &Payload) {
  unsigned char Head[9];
  if (!ReadAll(reinterpret_cast<char *>(Head), sizeof Head))
    return false;
  Kind = char(Head[0]);
  uint64_t N = 0;
  for (int I = 0; I != 8; ++I)
    N |= uint64_t(Head[1 + I]) << (8 * I);
  Payload.assign(N, '\0');
  return N == 0 || ReadAll(Payload.data(), N);
}

} // namespace native_helper
} // namespace clang

#endif // LLVM_CLANG_SEMA_NATIVEHELPERPROTOCOL_H
