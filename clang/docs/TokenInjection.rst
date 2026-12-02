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
reflections and native metafunctions.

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

``-fnative-call``, ``-fnative-macro-lib=<path>``
  Native metafunctions (``std::meta::native_call``) and the libraries that
  provide them. ``-fnative-macro-lib=`` implies ``-fnative-call``.

Every option except ``-fsplice-ctor-dtor`` implies ``-ftoken-injection``. All
of them require ``-std=c++26`` or later. The spellings and feature-test macros
(``__cpp_impl_token_injection``, ``__cpp_impl_token_reflections``,
``__cpp_impl_metaclass``) match the GCC implementation.

``-fti-test-hooks`` (``-cc1`` only) enables test-only entry points of the hook
layer used by the tests in ``clang/test/TokenInjection/infra``.
