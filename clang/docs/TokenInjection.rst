===============
Token Injection
===============

.. contents::
   :local:

Introduction
============

Token injection is an experimental extension built on C++26 reflection. It is
a research prototype of the design in WG21 P3294/P4380 (token sequences and
their injection) with further extensions: raw-token macros ``name!(...)``,
decorators ``@d`` that edit the declaration they are applied to while it is
still open, open-entity edits (``std::meta::remove``, ``add_base``,
``set_body``, ``set_initializer``), deferred class completion, token
reflections.

None of it is part of any C++ standard. Everything is off by default.

Options
=======

``-ftoken-injection``
  Token sequences ``^^{ ... }``, ``std::meta::queue_injection`` and the rest of
  P4380. Implies ``-freflection``.

``-fproc-macro``
  Raw-token macro calls ``name!(...)``.

``-fmacro-lookup=full|lexical``
  Which macro a call ``name!(...)`` names: ``full`` (the default) also finds
  friend macros of the class of the receiver and expression macros;
  ``lexical`` finds only what ordinary lookup of the name finds.

``-ftoken-reflections``
  Reflections of the tokens of declarations (``std::meta::function_body_of``
  and related functions).

``-fdecorators`` (also spelled ``-fmetaclass``)
  Decorators ``@d`` on declarations. Not available in Objective-C or
  Objective-C++, where ``@`` keeps its Objective-C meaning.

``-fsplice-ctor-dtor``
  Splicing reflections of constructors and destructors in calls. Implies
  ``-freflection`` only.

``-fnative-module-file=<file>``, ``-fnative-macro-lib=<path>``
  Native compile-time code (see below): the compiled module files of the
  native code (may be given several times) and the libraries with its built
  code.

``-fnative-calls=in-process|isolated|none``
  How native calls are run: in the compiler's process (``in-process``, the
  default); in a separate process, ``clang-native-helper`` from the
  compiler's own directory (``isolated``, clangd's default), where native code
  that crashes ends the helper, not the compiler: the call is an error and the
  next call starts a new helper, in which the native code's state starts again;
  or not at all (``none``): what depends on a call is left out, and a remark
  (``-Rnative-calls``) says so once. Without the helper, ``isolated`` is an
  error naming the missing file, except in clangd's default mode, which then
  runs no call, as ``none``. The helper ends when the compiler (or clangd)
  does, even while native code runs; clangd also has it killed when it
  abandons a parse. A library the helper cannot load, or a helper that
  cannot start, gives the same error as loading in the compiler.

``-fnative-cache-path=<dir>``
  Where the code the compiler generates for native calls is kept (default:
  ``$XDG_CACHE_HOME/gcpp-native``, else ``~/.cache/gcpp-native``;
  ``%LOCALAPPDATA%\gcpp-native`` on Windows).

Every option except ``-fsplice-ctor-dtor`` implies ``-ftoken-injection``. All
of them require ``-std=c++26`` or later. The spellings and feature-test macros
(``__cpp_impl_token_injection``, ``__cpp_impl_token_reflections``,
``__cpp_impl_metaclass``) are those of the project's specification
(``recon/spec/behavior.md``).

``-fti-test-hooks`` (``-cc1`` only) enables test-only entry points of the hook
layer used by the tests in ``clang/test/TokenInjection/infra``.

Native compile-time code
========================

A function declared with ``std::meta::native_consteval_as`` is called in
constant evaluation and runs as native code inside the compiler. Its
implementation (``std::meta::native_consteval_implementation_as``) is in a
module, compiled to a module file (``-fnative-module-file=``) and built into a
shared library (``-fnative-macro-lib=``). For each native function the
compiler generates a translation unit that imports the module files and calls
the function. It builds that unit into a shared library of its own, loads it
and calls it with the arguments as wire data. The generated unit sees only what
the modules make visible, so a module exports the types of its native functions'
signatures, for example with using-declarations. Values cross as wire types
(``std::meta::wire_as``). An exception crosses only if its type does.

Target of the native code
-------------------------

The native code is built for the target recorded in its module files, and all
of them must agree. The program's own target plays no part: the driver passes
the language options of its command line to the native build, but not the
target or code-generation options. The native build finds headers where the
module files found theirs (a module interface records its header search
paths, sysroot and C++ library). The program's library and toolchain options
(``-L``, ``-B``, ``--gcc-toolchain``, ``--gcc-install-dir``, ``--sysroot``,
``-stdlib``) are passed only when the native code is built for the program's
target. ``-Xclang -fnative-compile-arg=--target=<triple>`` names a target
explicitly.

On Windows the compiler is a mingw program. Native code built for mingw is a
mingw DLL with libc++. Native code built for the Microsoft ABI (module files
compiled with ``--target=x86_64-pc-windows-msvc``) is an MSVC DLL with the
Microsoft STL, which the compiler loads all the same:

- The native code uses a DLL runtime, release (``/MD``) or debug (``/MDd``),
  as its module files record. The library must use the same one. The
  generated DLL and the library pass C++ objects to each other, so they must
  share one C runtime heap. The static runtime (``/MT``) is therefore an
  error, and so is a library whose runtime differs from the module files'.
- An MSVC DLL exports only what it names (``lld-link`` and ``link`` have no
  "export all"). The library must export the native functions, with
  ``__declspec(dllexport)`` or a ``.def`` file.
- The compiler makes an MSVC import library (``.lib``) of the library to link
  the generated DLL with. Visual Studio's tools and Windows SDK are found as
  for any compile for the MSVC target.

``clang/test/TokenInjection/native/msvc-abi.cpp`` and the example
``examples/qt-native-meta`` of the P3294 project (Qt6Core, built with MSVC,
called at compile time) show it.

The MSVC target
===============

Programs can also be compiled for the Microsoft ABI with the Microsoft STL
(``--target=x86_64-pc-windows-msvc``, or ``clang-cl``). Reflections, added
members and decorators work as on other targets:

- ``std::meta::info`` is mangled as ``U__meta_info@__clang@@``.
- A reflection template argument is mangled as ``R``, then its Itanium
  mangling, then ``@``.
- A member added by token injection carries an extra scope ``[abi:inj<hash>]``.

The Windows package selects the platform runtime libraries for this target
(``--rtlib=platform``) and links with ``lld-link``.

Template arguments of types that are not structural
===================================================

With ``-freflection`` (no ``-ftoken-injection`` needed, no warning), a class
that is not structural can be a template argument type through a
specialization of ``std::meta::structural_interface`` (``<meta>``) with two
static functions: ``to_structural`` gives a value of a structural type ``R``,
``from_structural`` gives the class's value back. An optional third,
``display``, gives the text the compiler prints for the argument. A class is
also structural when its members and bases are structural in either way.

- The template is specialized on ``r = to_structural(v)``. The parameter is a
  constant object whose value is ``from_structural(r)``.
- ``to_structural(from_structural(r))`` must equal ``r``: this is checked for
  each argument.
- ``reflect_constant``, a deduced ``auto`` parameter, annotations and
  ``is_structural_type`` behave the same way.
- The library specializes it for ``basic_string_view`` and
  ``span<const T>`` (by their contents, in static storage), ``tuple`` and
  ``access_context``.

Template arguments and template parameter objects hold the value
``from_structural(r)``, and are mangled by it. Two arguments are the same
exactly when their ``r`` are: ``from_structural`` depends only on ``r``, and
the round trip is checked. What the argument stands for (``r`` and the text of
``display``) is kept for printing, also in PCH and module files. Without
``display``, the argument prints as ``Celsius-int{215}``: the type, a ``-``,
the type ``R``, then ``r``.

Template arguments of types that are not structural
===================================================

With ``-freflection`` (``-ftoken-injection`` is not needed, and there is no
warning), a class that is not structural can be the type of a template
argument through a specialization of ``std::meta::structural_interface``
(``<meta>``) with two static functions:

- ``to_structural`` gives a value of a structural type ``R``;
- ``from_structural`` gives the class's value back.

An optional third function, ``display``, gives the text the compiler prints for
the argument. A class is also structural when its members and bases are
structural in either way.

- The template is specialized on ``r = to_structural(v)``. The parameter is a
  constant object whose value is ``from_structural(r)``.
- ``to_structural(from_structural(r))`` must equal ``r``. This is checked for
  each argument.
- ``reflect_constant``, a deduced ``auto`` parameter, annotations and
  ``is_structural_type`` follow the same rules.
- The library specializes it for:

  - ``basic_string_view`` and ``span<const T>``, by their contents, which are
    put in static storage;
  - ``tuple``;
  - ``access_context``.

Template arguments and template parameter objects hold the value
``from_structural(r)`` and are mangled by it. Two arguments are the same
exactly when their ``r`` are the same: ``from_structural`` depends only on
``r``, and the round trip is checked.

What the argument stands for (``r`` and the text of ``display``) is kept for
printing, also in PCH and module files. Without ``display``, the argument is
printed as, for example, ``Celsius-int{215}``: the type, a ``-``, the type
``R``, then ``r``.
