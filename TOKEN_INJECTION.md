# clang-token-injection

A research prototype: Clang with C++26 static reflection (P2996 and related papers) and the token-injection
design of WG21 P4380R1 with its extensions (token sequences, injection, macros, decorators). It is developed
together with a GCC implementation of the same design; the project repository with the design documents,
decisions and test suites is <https://github.com/YiRanMushroom/cpp-token-injection>.

This is a fork of [llvm/llvm-project](https://github.com/llvm/llvm-project). The work starts from upstream commit
`300a2bcecfdaa58c832c1bd7f3c2b6f1c025ac85` (2026-12-02) and lives on the branch `token-injection` (default branch
of this fork); `main` is upstream's. LLVM's `README.md` and licence files are unchanged; all code here is under the
Apache License v2.0 with LLVM Exceptions.

## State

Branch `token-injection` follows the latest verified integration tag. Tags `ti-tNNN` are the integration tags: each
one was built and run against the targeted lit tests (reflection, token injection, constexpr exceptions, expansion
statements, consteval blocks); per-tag results and the per-paper state of C++26 reflection are in the project
repository (`recon/clang/status.md`). The constant evaluator used for all new work is the bytecode interpreter
(`-fexperimental-new-constant-interpreter`).

Options: `-freflection` (C++26 reflection), `-ftoken-injection`, `-fdecorators` (alias `-fmetaclass`),
`-freflection-alias-mangling=gcc|abi-proposal`, `-fnative-macro-path=`.

## Origin of code taken from elsewhere

Recorded per file in the project repository (`recon/clang/prior-art.md`, §6); in short:

| Source | What | How |
|---|---|---|
| llvm/llvm-project PRs #246812, #247165, #189410 (Timm Baeder) | constexpr exceptions in the bytecode interpreter | cherry-picked, authorship kept |
| llvm/llvm-project PR #208877 (Sirraide) | iterating expansion statements, `TokenInjectionHandler` shape | cherry-picked (authorship kept) and adapted |
| bloomberg/clang-p2996 (`p2996` branch) | reflection metafunctions (names, predicates, members, access, types, substitute), tests | adapted, notices kept, Co-authored-by |
| brevzin/llvm-project (`compiler-explorer/barry`) | token sequences and their literal parser, `__builtin_constexpr_diag`, member gather, `display_string_of` | adapted, Jump Trading notices kept, Co-authored-by |
| XRay3D/clang-p2996 (`p3294-token-injection`) | RecursiveASTVisitor fix for reflections | adapted, Co-authored-by |

No code was copied from GCC; GCC's behaviour and test expectations were used as a specification only.
