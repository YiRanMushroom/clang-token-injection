//===--- text_macros.cpp - Native metafunctions, text interface -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "macros.h"

#include <fstream>
#include <iterator>
#include <sstream>
#include <string>

namespace {
// The compiler copies a result before it calls the library again, so one
// buffer for all of them is enough.
std::string Buffer;

native_result succeed(std::string Text) {
  Buffer = std::move(Text);
  return {true, Buffer.c_str()};
}

native_result failWith(std::string Message) {
  Buffer = std::move(Message);
  return {false, Buffer.c_str()};
}

/// The text of a string literal: \p Content with quotes, backslashes and
/// newlines escaped.
std::string stringLiteral(const std::string &Content) {
  std::string Out = "\"";
  for (char C : Content) {
    if (C == '\n')
      Out += "\\n";
    else if (C == '"' || C == '\\')
      (Out += '\\') += C;
    else if (C != '\r')
      Out += C;
  }
  return Out + "\"";
}
} // namespace

extern "C" native_result embed_file(const char *Text) {
  std::string Arg(Text);
  if (Arg.size() < 2 || Arg.front() != '"' || Arg.back() != '"')
    return failWith("embed_file: expected one string literal, got: " + Arg);
  std::string Path = Arg.substr(1, Arg.size() - 2);
  std::ifstream In(Path, std::ios::binary);
  if (!In)
    return failWith("embed_file: cannot open " + Path);
  std::string Content((std::istreambuf_iterator<char>(In)),
                      std::istreambuf_iterator<char>());
  return succeed(stringLiteral(Content));
}

native_result make_getters(const char *Text) {
  std::istringstream Names{std::string(Text)};
  std::string Out;
  for (std::string Name; Names >> Name;)
    Out += "int get_" + Name + "() const { return " + Name + "; }\n";
  return succeed(Out);
}
