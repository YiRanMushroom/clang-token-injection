//===--- Cancellation.cpp -----------------------------------------*-C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "support/Cancellation.h"
#include <atomic>

namespace clang {
namespace clangd {

char CancelledError::ID = 0;

// We don't want a cancelable scope to "shadow" an enclosing one.
struct CancelState {
  std::shared_ptr<std::atomic<int>> Cancelled;
  const CancelState *Parent;
};
static Key<CancelState> StateKey;

std::pair<Context, Canceler> cancelableTask(int Reason) {
  assert(Reason != 0 && "Can't detect cancellation if Reason is zero");
  CancelState State;
  State.Cancelled = std::make_shared<std::atomic<int>>();
  State.Parent = Context::current().get(StateKey);
  return {
      Context::current().derive(StateKey, State),
      [Reason, Flag(State.Cancelled)] { *Flag = Reason; },
  };
}

namespace {
struct BuildStop {
  std::shared_ptr<std::atomic<bool>> Stopped;
  std::shared_ptr<std::atomic<bool>> Interrupted;
  const BuildStop *Parent;
};
Key<BuildStop> BuildStopKey;
} // namespace

std::pair<Context, Canceler> stoppableBuild() {
  BuildStop State;
  State.Stopped = std::make_shared<std::atomic<bool>>(false);
  State.Interrupted = std::make_shared<std::atomic<bool>>(false);
  State.Parent = Context::current().get(BuildStopKey);
  return {Context::current().derive(BuildStopKey, State),
          [Flag(State.Stopped)] { Flag->store(true); }};
}

bool buildStopped(const Context &Ctx) {
  for (const BuildStop *State = Ctx.get(BuildStopKey); State;
       State = State->Parent)
    if (State->Stopped->load())
      return true;
  return false;
}

bool interruptBuildIfStopped(const Context &Ctx) {
  bool Stopped = false;
  for (const BuildStop *State = Ctx.get(BuildStopKey); State;
       State = State->Parent)
    if (State->Stopped->load()) {
      State->Interrupted->store(true);
      Stopped = true;
    }
  return Stopped;
}

bool buildInterrupted(const Context &Ctx) {
  for (const BuildStop *State = Ctx.get(BuildStopKey); State;
       State = State->Parent)
    if (State->Interrupted->load())
      return true;
  return false;
}

Context withoutBuild(const Context &Ctx) {
  // A build of its own that nobody stops ends the chain.
  BuildStop State;
  State.Stopped = std::make_shared<std::atomic<bool>>(false);
  State.Interrupted = std::make_shared<std::atomic<bool>>(false);
  State.Parent = nullptr;
  return Ctx.derive(BuildStopKey, State);
}

int isCancelled(const Context &Ctx) {
  for (const CancelState *State = Ctx.get(StateKey); State != nullptr;
       State = State->Parent)
    if (int Reason = State->Cancelled->load())
      return Reason;
  return 0;
}

} // namespace clangd
} // namespace clang
