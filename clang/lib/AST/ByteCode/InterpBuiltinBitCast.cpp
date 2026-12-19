//===-------------------- InterpBuiltinBitCast.cpp --------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#include "InterpBuiltinBitCast.h"
#include "BitcastBuffer.h"
#include "Boolean.h"
#include "Char.h"
#include "Context.h"
#include "Floating.h"
#include "Integral.h"
#include "InterpState.h"
#include "MemberPointer.h"
#include "Pointer.h"
#include "RawMemory.h"
#include "Record.h"
#include "Reflect.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/RecordLayout.h"
#include "clang/Basic/TargetInfo.h"

#include <variant>

using namespace clang;
using namespace clang::interp;

/// Implement __builtin_bit_cast and related operations.
/// Since our internal representation for data is more complex than
/// something we can simply memcpy or memcmp, we first bitcast all the data
/// into a buffer, which we then later use to copy the data into the target.

// TODO:
//  - Try to minimize heap allocations.
//  - Optimize the common case of only pushing and pulling full
//    bytes to/from the buffer.

enum class Result { Success, Skip, Failure };

/// Used to iterate over pointer fields.
using DataFunc =
    llvm::function_ref<Result(PtrView P, PrimType Ty, Bits BitOffset,
                              Bits FullBitWidth, bool PackedBools)>;

#define BITCAST_TYPE_SWITCH(Expr, B)                                           \
  do {                                                                         \
    switch (Expr) {                                                            \
      TYPE_SWITCH_CASE(PT_Sint8, B)                                            \
      TYPE_SWITCH_CASE(PT_Uint8, B)                                            \
      TYPE_SWITCH_CASE(PT_Sint16, B)                                           \
      TYPE_SWITCH_CASE(PT_Uint16, B)                                           \
      TYPE_SWITCH_CASE(PT_Sint32, B)                                           \
      TYPE_SWITCH_CASE(PT_Uint32, B)                                           \
      TYPE_SWITCH_CASE(PT_Sint64, B)                                           \
      TYPE_SWITCH_CASE(PT_Uint64, B)                                           \
      TYPE_SWITCH_CASE(PT_IntAP, B)                                            \
      TYPE_SWITCH_CASE(PT_IntAPS, B)                                           \
      TYPE_SWITCH_CASE(PT_Bool, B)                                             \
    default:                                                                   \
      llvm_unreachable("Unhandled bitcast type");                              \
    }                                                                          \
  } while (0)

#define BITCAST_TYPE_SWITCH_FIXED_SIZE(Expr, B)                                \
  do {                                                                         \
    switch (Expr) {                                                            \
      TYPE_SWITCH_CASE(PT_Sint8, B)                                            \
      TYPE_SWITCH_CASE(PT_Uint8, B)                                            \
      TYPE_SWITCH_CASE(PT_Sint16, B)                                           \
      TYPE_SWITCH_CASE(PT_Uint16, B)                                           \
      TYPE_SWITCH_CASE(PT_Sint32, B)                                           \
      TYPE_SWITCH_CASE(PT_Uint32, B)                                           \
      TYPE_SWITCH_CASE(PT_Sint64, B)                                           \
      TYPE_SWITCH_CASE(PT_Uint64, B)                                           \
      TYPE_SWITCH_CASE(PT_Bool, B)                                             \
    default:                                                                   \
      llvm_unreachable("Unhandled bitcast type");                              \
    }                                                                          \
  } while (0)

// FIXME: It is unfortunate that we have this function at all, but we can read
// from a StringPointer. In the later callback-based reading and writing paths,
// we do assume a BlockPointer though.
static std::pair<Block *, std::unique_ptr<Descriptor>>
convertToBlockPointer(const Context &Ctx, const StringPointer &SP) {
  const StringLiteral *S = SP.getLiteral();
  const size_t CharWidth = S->getCharByteWidth();
  const size_t BitWidth = CharWidth * Ctx.getCharBit();
  unsigned StringLength = S->getLength();

  OptPrimType CharType =
      Ctx.classify(S->getType()->castAsArrayTypeUnsafe()->getElementType());
  assert(CharType);

  // Create a descriptor for the string.
  std::unique_ptr<Descriptor> Desc = std::make_unique<Descriptor>(
      S, S->getType().getTypePtr(), *CharType, StringLength + 1,
      /*IsConst=*/true,
      /*isTemporary=*/false,
      /*isMutable=*/false,
      /*IsVolatile=*/false);

  // Allocate storage for the string.
  // The byte length does not include the null terminator.
  auto *Memory = new std::byte[sizeof(Block) + Desc->getAllocSize()];
  auto *B = new (Memory) Block(Ctx.getEvalID(), Desc.get(), Block::None);
  B->invokeCtor();

  Pointer Ptr(B);
  if (CharWidth == 1) {
    std::memcpy(&Ptr.elem<char>(0), S->getString().data(), StringLength);
  } else {
    // Construct the string in storage.
    for (unsigned I = 0; I <= StringLength; ++I) {
      uint32_t CodePoint = I == StringLength ? 0 : S->getCodeUnit(I);
      INT_TYPE_SWITCH_NO_BOOL(*CharType,
                              Ptr.elem<T>(I) = T::from(CodePoint, BitWidth););
    }
  }
  Ptr.initializeAllElements();
  return std::make_pair(std::move(B), std::move(Desc));
}

/// We use this to recursively iterate over all fields and elements of a pointer
/// and extract relevant data for a bitcast.
static Result enumerateData(PtrView P, const Context &Ctx, Bits Offset,
                            Bits BitsToRead, DataFunc F, bool Initialize) {
  const Descriptor *FieldDesc = P.getFieldDesc();
  assert(FieldDesc);

  // Primitives.
  if (FieldDesc->isPrimitive()) {
    Bits FullBitWidth =
        Bits(Ctx.getASTContext().getTypeSize(FieldDesc->getType()));
    return F(P, FieldDesc->getPrimType(), Offset, FullBitWidth,
             /*PackedBools=*/false);
  }

  // Primitive arrays.
  if (FieldDesc->isPrimitiveArray()) {
    QualType ElemType = FieldDesc->getElemQualType();
    Bits ElemSize = Bits(Ctx.getASTContext().getTypeSize(ElemType));
    PrimType ElemT = *Ctx.classify(ElemType);
    // Special case, since the bools here are packed.
    bool PackedBools =
        FieldDesc->getType()->isPackedVectorBoolType(Ctx.getASTContext());
    unsigned NumElems = FieldDesc->getNumElems();
    bool Ok = true;
    for (unsigned I = P.getIndex(); I != NumElems; ++I) {
      Result Res = F(P.atIndex(I), ElemT, Offset, ElemSize, PackedBools);

      Ok = Ok && (Res == Result::Success);
      Offset += PackedBools ? Bits(1) : ElemSize;
      if (Offset >= BitsToRead)
        break;
    }
    return Ok ? Result::Success : Result::Skip;
  }

  // Composite arrays.
  if (FieldDesc->isCompositeArray()) {
    QualType ElemType = FieldDesc->getElemQualType();
    Bits ElemSize = Bits(Ctx.getASTContext().getTypeSize(ElemType));
    for (unsigned I = P.getIndex(); I != FieldDesc->getNumElems(); ++I) {
      enumerateData(P.atIndex(I).narrow(), Ctx, Offset, BitsToRead, F,
                    Initialize);
      Offset += ElemSize;
      if (Offset >= BitsToRead)
        break;
    }
    return Result::Success;
  }

  // Records.
  if (FieldDesc->isRecord()) {
    const Record *R = FieldDesc->ElemRecord;
    if (R->getDecl()->isInvalidDecl())
      return Result::Failure;
    const ASTRecordLayout &Layout =
        Ctx.getASTContext().getASTRecordLayout(R->getDecl());
    bool Ok = true;

    for (const Record::Field &Fi : R->fields()) {
      if (Fi.isUnnamedBitField())
        continue;

      PtrView Elem = P.atField(Fi.Offset);
      Bits BitOffset =
          Offset + Bits(Layout.getFieldOffset(Fi.Decl->getFieldIndex()));
      Result Res =
          enumerateData(Elem, Ctx, BitOffset, BitsToRead, F, Initialize);
      if (Initialize) {
        if (Res == Result::Success)
          Elem.initialize();
        else if (Res == Result::Skip)
          Elem.startLifetime();
      }
      Ok = Ok && Res != Result::Failure;
    }
    for (const Record::Base &B : R->bases()) {
      PtrView Elem = P.atField(B.Offset);
      if (!Initialize && !Elem.isInitialized())
        return Result::Failure;

      CharUnits ByteOffset =
          Layout.getBaseClassOffset(cast<CXXRecordDecl>(B.Decl));
      Bits BitOffset = Offset + Bits(Ctx.getASTContext().toBits(ByteOffset));
      Result Res =
          enumerateData(Elem, Ctx, BitOffset, BitsToRead, F, Initialize);
      if (Initialize) {
        if (Res == Result::Success)
          Elem.initialize();
        else if (Res == Result::Skip)
          Elem.startLifetime();
      }
      Ok = Ok && Res != Result::Failure;
    }
    return Ok ? Result::Success : Result::Failure;
  }

  llvm_unreachable("Unhandled data type");
}

static bool enumeratePointerFields(const Pointer &P, const Context &Ctx,
                                   Bits BitsToRead, DataFunc F,
                                   bool Initialize) {

  if (P.isStringPointer()) {
    auto [B, Desc] = convertToBlockPointer(Ctx, P.asStringPointer());

    bool Result = enumerateData(Pointer(B).atIndex(P.getIndex()).view(), Ctx,
                                Bits::zero(), BitsToRead, F,
                                Initialize) == Result::Failure;
    delete[] reinterpret_cast<std::byte *>(B);
    return Result;
  }

  return enumerateData(P.view(), Ctx, Bits::zero(), BitsToRead, F,
                       Initialize) != Result::Failure;
}

//  This function is constexpr if and only if To, From, and the types of
//  all subobjects of To and From are types T such that...
//  (3.1) - is_union_v<T> is false;
//  (3.2) - is_pointer_v<T> is false;
//  (3.3) - is_member_pointer_v<T> is false;
//  (3.4) - is_volatile_v<T> is false; and
//  (3.5) - T has no non-static data members of reference type
//
// NOTE: This is a version of checkBitCastConstexprEligibilityType() in
// ExprConstant.cpp.
static bool checkBitcastType(InterpState &S, CodePtr OpPC, QualType T,
                             bool IsToType) {
  enum {
    E_Union = 0,
    E_Pointer,
    E_MemberPointer,
    E_Volatile,
    E_Reference,
    E_Reflection,
  };
  enum { C_Member, C_Base };

  auto diag = [&](int Reason) -> bool {
    const Expr *E = S.Current->getExpr(OpPC);
    S.FFDiag(E, diag::note_constexpr_bit_cast_invalid_type)
        << static_cast<int>(IsToType) << (Reason == E_Reference) << Reason
        << E->getSourceRange();
    return false;
  };
  auto note = [&](int Construct, QualType NoteType,
                  SourceRange NoteRange) -> bool {
    S.Note(NoteRange.getBegin(), diag::note_constexpr_bit_cast_invalid_subtype)
        << NoteType << Construct << T.getUnqualifiedType() << NoteRange;
    return false;
  };
  auto unsupported = [&](QualType T) -> bool {
    S.FFDiag(S.Current->getSource(OpPC),
             diag::note_constexpr_bit_cast_unsupported_type)
        << T;
    return false;
  };

  T = T.getCanonicalType();

  if (T->isUnionType())
    return diag(E_Union);
  if (T->isPointerType())
    return diag(E_Pointer);
  if (T->isMemberPointerType())
    return diag(E_MemberPointer);
  if (T.isVolatileQualified())
    return diag(E_Volatile);
  // P4101: the representation of a reflection is not observable in a
  // constant expression.
  if (T->isMetaInfoType())
    return diag(E_Reflection);

  if (const RecordDecl *RD = T->getAsRecordDecl()) {
    if (const auto *CXXRD = dyn_cast<CXXRecordDecl>(RD)) {
      for (const CXXBaseSpecifier &BS : CXXRD->bases()) {
        if (!checkBitcastType(S, OpPC, BS.getType(), IsToType))
          return note(C_Base, BS.getType(), BS.getBeginLoc());
      }
    }
    for (const FieldDecl *FD : RD->fields()) {
      if (FD->getType()->isReferenceType())
        return diag(E_Reference);
      if (!checkBitcastType(S, OpPC, FD->getType(), IsToType))
        return note(C_Member, FD->getType(), FD->getSourceRange());
    }
  }

  if (T->isArrayType() &&
      !checkBitcastType(S, OpPC, S.getASTContext().getBaseElementType(T),
                        IsToType))
    return false;

  if (const auto *VT = T->getAs<VectorType>()) {
    const ASTContext &ASTCtx = S.getASTContext();
    QualType EltTy = VT->getElementType();
    unsigned NElts = VT->getNumElements();
    unsigned EltSize =
        VT->isPackedVectorBoolType(ASTCtx) ? 1 : ASTCtx.getTypeSize(EltTy);

    if ((NElts * EltSize) % ASTCtx.getCharWidth() != 0) {
      // The vector's size in bits is not a multiple of the target's byte size,
      // so its layout is unspecified. For now, we'll simply treat these cases
      // as unsupported (this should only be possible with OpenCL bool vectors
      // whose element count isn't a multiple of the byte size).
      S.FFDiag(S.Current->getSource(OpPC),
               diag::note_constexpr_bit_cast_invalid_vector)
          << QualType(VT, 0) << EltSize << NElts << ASTCtx.getCharWidth();
      return false;
    }

    if (EltTy->isRealFloatingType() &&
        &ASTCtx.getFloatTypeSemantics(EltTy) == &APFloat::x87DoubleExtended()) {
      // The layout for x86_fp80 vectors seems to be handled very inconsistently
      // by both clang and LLVM, so for now we won't allow bit_casts involving
      // it in a constexpr context.
      return unsupported(EltTy);
    }
  }

  if (T->isBlockPointerType())
    return unsupported(T);

  return true;
}

bool clang::interp::readPointerToBuffer(const Context &Ctx,
                                        const Pointer &FromPtr,
                                        BitcastBuffer &Buffer,
                                        bool ReturnOnUninit) {
  const ASTContext &ASTCtx = Ctx.getASTContext();
  Endian TargetEndianness =
      ASTCtx.getTargetInfo().isLittleEndian() ? Endian::Little : Endian::Big;

  return enumeratePointerFields(
      FromPtr, Ctx, Buffer.size(),
      [&](PtrView P, PrimType T, Bits BitOffset, Bits FullBitWidth,
          bool PackedBools) -> Result {
        Bits BitWidth = FullBitWidth;

        if (const FieldDecl *FD = P.getField(); FD && FD->isBitField())
          BitWidth = Bits(std::min(FD->getBitWidthValue(),
                                   (unsigned)FullBitWidth.getQuantity()));
        else if (T == PT_Bool && PackedBools)
          BitWidth = Bits(1);

        if (BitWidth.isZero())
          return Result::Skip;

        // Bits will be left uninitialized and diagnosed when reading.
        if (!P.isInitialized())
          return Result::Skip;

        if (T == PT_Ptr) {
          assert(P.getType()->isNullPtrType());
          // Clang treats nullptr_t has having NO bits in its value
          // representation. So, we accept it here and leave its bits
          // uninitialized.
          return Result::Skip;
        }

        assert(P.isInitialized());
        auto Buff = std::make_unique<std::byte[]>(FullBitWidth.roundToBytes());
        // Work around floating point types that contain unused padding bytes.
        // This is really just `long double` on x86, which is the only
        // fundamental type with padding bytes.
        if (T == PT_Float) {
          const Floating &F = P.deref<Floating>();
          Bits NumBits = Bits(
              llvm::APFloatBase::getSizeInBits(F.getAPFloat().getSemantics()));
          assert(NumBits.isFullByte());
          assert(NumBits.getQuantity() <= FullBitWidth.getQuantity());
          F.bitcastToMemory(Buff.get());
          // Now, only (maybe) swap the actual size of the float, excluding
          // the padding bits.
          if (llvm::sys::IsBigEndianHost)
            swapBytes(Buff.get(), NumBits.roundToBytes());

          Buffer.markInitialized(BitOffset, NumBits);
        } else {
          BITCAST_TYPE_SWITCH(T, {
            auto Val = P.deref<T>();
            if (!Val.isNumber())
              return Result::Failure;
            Val.bitcastToMemory(Buff.get());
          });

          if (llvm::sys::IsBigEndianHost)
            swapBytes(Buff.get(), FullBitWidth.roundToBytes());
          Buffer.markInitialized(BitOffset, BitWidth);
        }

        Buffer.pushData(Buff.get(), BitOffset, BitWidth, TargetEndianness);
        return Result::Success;
      },
      false);
}

bool clang::interp::DoBitCast(InterpState &S, CodePtr OpPC, const Pointer &Ptr,
                              std::byte *Buff, Bits BitWidth, Bits FullBitWidth,
                              bool &HasIndeterminateBits) {
  assert(Ptr.isLive());
  assert(Ptr.isReadablePointerType());
  assert(Buff);
  assert(BitWidth <= FullBitWidth);
  assert(FullBitWidth.isFullByte());
  assert(BitWidth.isFullByte());

  BitcastBuffer Buffer(FullBitWidth);
  size_t BuffSize = FullBitWidth.roundToBytes();
  QualType DataType = Ptr.getType();
  if (!checkBitcastType(S, OpPC, DataType, /*IsToType=*/false))
    return false;

  bool Success = readPointerToBuffer(S.getContext(), Ptr, Buffer,
                                     /*ReturnOnUninit=*/false);
  HasIndeterminateBits = !Buffer.rangeInitialized(Bits::zero(), BitWidth);

  const ASTContext &ASTCtx = S.getASTContext();
  Endian TargetEndianness =
      ASTCtx.getTargetInfo().isLittleEndian() ? Endian::Little : Endian::Big;
  auto B =
      Buffer.copyBits(Bits::zero(), BitWidth, FullBitWidth, TargetEndianness);

  std::memcpy(Buff, B.get(), BuffSize);

  if (llvm::sys::IsBigEndianHost)
    swapBytes(Buff, BitWidth.roundToBytes());

  return Success;
}
bool clang::interp::DoBitCastPtr(InterpState &S, CodePtr OpPC,
                                 const Pointer &FromPtr, Pointer &ToPtr) {
  const ASTContext &ASTCtx = S.getASTContext();
  CharUnits ObjectReprChars = ASTCtx.getTypeSizeInChars(ToPtr.getType());

  return DoBitCastPtr(S, OpPC, FromPtr, ToPtr, ObjectReprChars.getQuantity());
}

bool clang::interp::DoBitCastPtr(InterpState &S, CodePtr OpPC,
                                 const Pointer &FromPtr, Pointer &ToPtr,
                                 size_t Size) {
  assert(FromPtr.isLive());
  assert(FromPtr.isBlockPointer());
  assert(ToPtr.isBlockPointer());

  QualType FromType = FromPtr.getFieldDesc()->getDataType(S.getASTContext());
  QualType ToType = ToPtr.getFieldDesc()->getDataType(S.getASTContext());

  if (!checkBitcastType(S, OpPC, ToType, /*IsToType=*/true))
    return false;
  if (!checkBitcastType(S, OpPC, FromType, /*IsToType=*/false))
    return false;

  const ASTContext &ASTCtx = S.getASTContext();
  BitcastBuffer Buffer(Bytes(Size).toBits());
  readPointerToBuffer(S.getContext(), FromPtr, Buffer,
                      /*ReturnOnUninit=*/false);

  // Now read the values out of the buffer again and into ToPtr.
  Endian TargetEndianness =
      ASTCtx.getTargetInfo().isLittleEndian() ? Endian::Little : Endian::Big;
  bool Success = enumeratePointerFields(
      ToPtr, S.getContext(), Buffer.size(),
      [&](PtrView P, PrimType T, Bits BitOffset, Bits FullBitWidth,
          bool PackedBools) -> Result {
        QualType PtrType = P.getType();
        if (T == PT_Float) {
          const auto &Semantics = ASTCtx.getFloatTypeSemantics(PtrType);
          Bits NumBits = Bits(llvm::APFloatBase::getSizeInBits(Semantics));
          assert(NumBits.isFullByte());
          assert(NumBits.getQuantity() <= FullBitWidth.getQuantity());
          auto M = Buffer.copyBits(BitOffset, NumBits, FullBitWidth,
                                   TargetEndianness);

          if (llvm::sys::IsBigEndianHost)
            swapBytes(M.get(), NumBits.roundToBytes());

          Floating R = S.allocFloat(Semantics);
          Floating::bitcastFromMemory(M.get(), Semantics, &R);
          P.deref<Floating>() = R;
          P.initialize();
          return Result::Success;
        }

        Bits BitWidth;
        if (const FieldDecl *FD = P.getField(); FD && FD->isBitField())
          BitWidth = Bits(std::min(FD->getBitWidthValue(),
                                   (unsigned)FullBitWidth.getQuantity()));
        else if (T == PT_Bool && PackedBools)
          BitWidth = Bits(1);
        else
          BitWidth = FullBitWidth;

        // If any of the bits are uninitialized, we need to abort unless the
        // target type is std::byte or unsigned char.
        bool Initialized = Buffer.rangeInitialized(BitOffset, BitWidth);
        if (!Initialized) {
          if (!PtrType->isStdByteType() &&
              !PtrType->isSpecificBuiltinType(BuiltinType::UChar) &&
              !PtrType->isSpecificBuiltinType(BuiltinType::Char_U)) {
            const Expr *E = S.Current->getExpr(OpPC);
            S.FFDiag(E, diag::note_constexpr_bit_cast_indet_dest)
                << PtrType << S.getLangOpts().CharIsSigned
                << E->getSourceRange();

            return Result::Failure;
          }
          return Result::Skip;
        }

        auto Memory = Buffer.copyBits(BitOffset, BitWidth, FullBitWidth,
                                      TargetEndianness);
        if (llvm::sys::IsBigEndianHost)
          swapBytes(Memory.get(), FullBitWidth.roundToBytes());

        if (T == PT_IntAPS) {
          P.deref<IntegralAP<true>>() =
              S.allocAP<IntegralAP<true>>(FullBitWidth.getQuantity());
          IntegralAP<true>::bitcastFromMemory(Memory.get(),
                                              FullBitWidth.getQuantity(),
                                              &P.deref<IntegralAP<true>>());
        } else if (T == PT_IntAP) {
          P.deref<IntegralAP<false>>() =
              S.allocAP<IntegralAP<false>>(FullBitWidth.getQuantity());
          IntegralAP<false>::bitcastFromMemory(Memory.get(),
                                               FullBitWidth.getQuantity(),
                                               &P.deref<IntegralAP<false>>());
        } else {
          BITCAST_TYPE_SWITCH_FIXED_SIZE(T, {
            if (BitWidth.nonZero())
              P.deref<T>() = T::bitcastFromMemory(Memory.get(), T::bitWidth())
                                 .truncate(BitWidth.getQuantity());
            else
              P.deref<T>() = T::zero();
          });
        }
        P.initialize();
        return Result::Success;
      },
      true);

  return Success;
}

using PrimTypeVariant =
    std::variant<Pointer, MemberPointer, FixedPoint, Char<false>, Char<true>,
                 Integral<16, false>, Integral<16, true>, Integral<32, false>,
                 Integral<32, true>, Integral<64, false>, Integral<64, true>,
                 IntegralAP<true>, IntegralAP<false>, Boolean, Floating,
                 Reflect>;

// NB: This implementation isn't exactly ideal, but:
//   1) We can't just do a bitcast here since we need to be able to
//      copy pointers.
//   2) This also needs to handle overlapping regions.
//   3) We currently have no way of iterating over the fields of a pointer
//      backwards.
bool clang::interp::DoMemcpy(InterpState &S, CodePtr OpPC,
                             const Pointer &SrcPtr, const Pointer &DestPtr,
                             Bits Size) {
  assert(SrcPtr.isReadablePointerType());
  assert(DestPtr.isBlockPointer());

  llvm::SmallVector<PrimTypeVariant> Values;

  if (SrcPtr.isStringPointer()) {
    const auto &SP = SrcPtr.asStringPointer();

    auto [B, Desc] = convertToBlockPointer(S.getContext(), SP);
    enumeratePointerFields(
        Pointer(B).atIndex(SrcPtr.getIndex()), S.getContext(), Size,
        [&](const PtrView P, PrimType T, Bits BitOffset, Bits FullBitWidth,
            bool PackedBools) -> Result {
          TYPE_SWITCH(T, { Values.push_back(P.deref<T>()); });
          return Result::Success;
        },
        false);

    delete[] B;
  } else {

    enumeratePointerFields(
        SrcPtr, S.getContext(), Size,
        [&](const PtrView P, PrimType T, Bits BitOffset, Bits FullBitWidth,
            bool PackedBools) -> Result {
          TYPE_SWITCH(T, { Values.push_back(P.deref<T>()); });
          return Result::Success;
        },
        false);
  }

  unsigned ValueIndex = 0;
  enumeratePointerFields(
      DestPtr, S.getContext(), Size,
      [&](const PtrView P, PrimType T, Bits BitOffset, Bits FullBitWidth,
          bool PackedBools) -> Result {
        TYPE_SWITCH(T, {
          P.deref<T>() = std::get<T>(Values[ValueIndex]);
          P.initialize();
        });

        ++ValueIndex;
        return Result::Success;
      },
      true);

  // We should've read all the values into DestPtr.
  assert(ValueIndex == Values.size());

  return true;
}

static Bits objectBits(const Context &Ctx, const Pointer &P) {
  const ASTContext &ASTCtx = Ctx.getASTContext();
  return Bits(ASTCtx.getTypeSize(P.getFieldDesc()->getDataType(ASTCtx)));
}

/// One initialized primitive of type \p T at \p P to the raw memory \p At.
static bool writePrimitiveToRaw(InterpState &S, PtrView P, PrimType T,
                                std::byte *At) {
  switch (T) {
  case PT_Reflect: {
    uint64_t H = S.getRawMemory().handle(P.deref<Reflect>().getValue());
    std::memcpy(At, &H, sizeof(H));
    return true;
  }
  case PT_Float:
    P.deref<Floating>().bitcastToMemory(At);
    return true;
  case PT_IntAP:
  case PT_IntAPS: {
    // All of its storage: the width of a bit-precise integer need not be a
    // multiple of 8 bits.
    unsigned Storage = S.getASTContext().getTypeSize(P.getType());
    APInt V = T == PT_IntAPS
                  ? P.deref<IntegralAP<true>>().getValue().sext(Storage)
                  : P.deref<IntegralAP<false>>().getValue().zext(Storage);
    llvm::StoreIntToMemory(V, reinterpret_cast<uint8_t *>(At), Storage / 8);
    return true;
  }
  case PT_Ptr:
  case PT_MemberPtr:
  case PT_FixedPoint:
    return false;
  default:
    break;
  }
  BITCAST_TYPE_SWITCH(T, {
    auto V = P.deref<T>();
    if (!V.isNumber())
      return false;
    V.bitcastToMemory(At);
  });
  return true;
}

/// Sets bits [\p Width, \p Full) of \p V (bits numbered from the least
/// significant of each byte, bytes in order) to bit Width - 1 if \p Signed,
/// else to zero: the value of the low Width bits, extended.
static void extendBits(std::byte *V, unsigned Width, unsigned Full,
                       bool Signed) {
  bool Negative = Signed && Width != 0 &&
                  ((V[(Width - 1) / 8] >> ((Width - 1) % 8)) & std::byte{1}) !=
                      std::byte{0};
  for (uint64_t I = Width; I < Full; ++I) {
    std::byte Bit = std::byte{1} << (I % 8);
    V[I / 8] = Negative ? V[I / 8] | Bit : V[I / 8] & ~Bit;
  }
}

/// The reverse: the primitive at \p P (\p Width bits) from \p At,
/// initialized.
static bool readPrimitiveFromRaw(InterpState &S, const std::byte *At, PtrView P,
                                 PrimType T, Bits Width) {
  // A bit-precise integer narrower than its storage: the bits above its
  // width are padding, and its value is its width's bits, extended as its
  // signedness says.
  SmallVector<std::byte, 16> Extended;
  unsigned IntWidth = Width.getQuantity();
  if (const auto *BT = P.getType()->getAs<BitIntType>();
      BT && BT->getNumBits() < Width.getQuantity()) {
    IntWidth = BT->getNumBits();
    Extended.assign(At, At + Width.roundToBytes());
    extendBits(Extended.data(), IntWidth, Width.getQuantity(), BT->isSigned());
    At = Extended.data();
  }
  switch (T) {
  case PT_Reflect: {
    uint64_t H;
    std::memcpy(&H, At, sizeof(H));
    P.deref<Reflect>() = Reflect(S.getRawMemory().reflection(H));
    break;
  }
  case PT_Float: {
    const auto &Semantics =
        S.getASTContext().getFloatTypeSemantics(P.getType());
    Floating R = S.allocFloat(Semantics);
    Floating::bitcastFromMemory(At, Semantics, &R);
    P.deref<Floating>() = R;
    break;
  }
  case PT_IntAPS:
  case PT_IntAP: {
    // All of its storage, then its width's bits (above).
    APInt V(Width.getQuantity(), 0);
    llvm::LoadIntFromMemory(V, reinterpret_cast<const uint8_t *>(At),
                            Width.roundToBytes());
    V = V.trunc(IntWidth);
    if (T == PT_IntAPS) {
      P.deref<IntegralAP<true>>() = S.allocAP<IntegralAP<true>>(IntWidth);
      P.deref<IntegralAP<true>>().copy(V);
    } else {
      P.deref<IntegralAP<false>>() = S.allocAP<IntegralAP<false>>(IntWidth);
      P.deref<IntegralAP<false>>().copy(V);
    }
    break;
  }
  case PT_Ptr:
  case PT_MemberPtr:
  case PT_FixedPoint:
    return false;
  default:
    BITCAST_TYPE_SWITCH_FIXED_SIZE(
        T, { P.deref<T>() = T::bitcastFromMemory(At, T::bitWidth()); });
    break;
  }
  P.initialize();
  return true;
}

/// The width of the bit-field at \p P, or zero if it is not one.
static unsigned bitFieldWidth(PtrView P, Bits FullBitWidth) {
  if (const FieldDecl *FD = P.getField(); FD && FD->isBitField())
    return std::min(FD->getBitWidthValue(),
                    (unsigned)FullBitWidth.getQuantity());
  return 0;
}

/// Copies \p Width bits from bit \p FromBit of \p From to bit \p ToBit of
/// \p To (bits numbered from the least significant of each byte, bytes in
/// order: the layout of a little-endian target).
static void copyBits(const std::byte *From, uint64_t FromBit, std::byte *To,
                     uint64_t ToBit, uint64_t Width) {
  for (uint64_t I = 0; I != Width; ++I) {
    uint64_t F = FromBit + I, T = ToBit + I;
    std::byte Bit = (From[F / 8] >> (F % 8)) & std::byte{1};
    To[T / 8] = (To[T / 8] & ~(std::byte{1} << (T % 8))) | (Bit << (T % 8));
  }
}

bool clang::interp::writeObjectToRaw(InterpState &S, const Pointer &Src,
                                     std::byte *Dst) {
  bool Little = S.getASTContext().getTargetInfo().isLittleEndian();
  return enumeratePointerFields(
      Src, S.getContext(), objectBits(S.getContext(), Src),
      [&](PtrView P, PrimType T, Bits BitOffset, Bits FullBitWidth,
          bool) -> Result {
        if (!P.isInitialized())
          return Result::Skip;
        if (const FieldDecl *FD = P.getField(); FD && FD->isBitField()) {
          // Only its bits, at its bit offset (the bit-field layout of
          // little-endian targets).
          unsigned W = bitFieldWidth(P, FullBitWidth);
          if (W == 0)
            return Result::Skip;
          if (!Little || llvm::sys::IsBigEndianHost)
            return Result::Failure;
          SmallVector<std::byte, 16> V(FullBitWidth.roundToBytes());
          if (!writePrimitiveToRaw(S, P, T, V.data()))
            return Result::Failure;
          copyBits(V.data(), 0, Dst, BitOffset.getQuantity(), W);
          return Result::Success;
        }
        return writePrimitiveToRaw(S, P, T, Dst + BitOffset.getQuantity() / 8)
                   ? Result::Success
                   : Result::Failure;
      },
      /*Initialize=*/false);
}

/// Reads the bit-field \p FD at \p P (of type \p T, \p FullBitWidth bits
/// of storage) from bit \p BitOffset of \p Src: its bits, extended to its
/// type as the type's signedness says.
static bool readBitFieldFromRaw(InterpState &S, const std::byte *Src, PtrView P,
                                const FieldDecl *FD, PrimType T, Bits BitOffset,
                                Bits FullBitWidth) {
  unsigned W = bitFieldWidth(P, FullBitWidth);
  SmallVector<std::byte, 16> V(FullBitWidth.roundToBytes());
  copyBits(Src, BitOffset.getQuantity(), V.data(), 0, W);
  if (W != 0)
    extendBits(V.data(), W, FullBitWidth.getQuantity(),
               FD->getType()->isSignedIntegerOrEnumerationType());
  return readPrimitiveFromRaw(S, V.data(), P, T, FullBitWidth);
}

bool clang::interp::readObjectFromRaw(InterpState &S, const std::byte *Src,
                                      const Pointer &Dst) {
  bool Little = S.getASTContext().getTargetInfo().isLittleEndian();
  if (!Dst.isRoot() && Dst.inUnion())
    Dst.activate();
  return enumeratePointerFields(
      Dst, S.getContext(), objectBits(S.getContext(), Dst),
      [&](PtrView P, PrimType T, Bits BitOffset, Bits FullBitWidth,
          bool) -> Result {
        if (const FieldDecl *FD = P.getField(); FD && FD->isBitField()) {
          if (!Little || llvm::sys::IsBigEndianHost)
            return Result::Failure;
          return readBitFieldFromRaw(S, Src, P, FD, T, BitOffset, FullBitWidth)
                     ? Result::Success
                     : Result::Failure;
        }
        return readPrimitiveFromRaw(S, Src + BitOffset.getQuantity() / 8, P, T,
                                    FullBitWidth)
                   ? Result::Success
                   : Result::Failure;
      },
      /*Initialize=*/true);
}

/// The elements [First, First + N) of one array, or the single object First
/// (N == 1), and their size in raw memory; false if they are not there.
static bool rangeOf(InterpState &S, const Pointer &First, uint64_t N,
                    uint64_t &Size) {
  if (!First.isBlockPointer() || !First.isLive())
    return false;
  const Descriptor *D = First.getFieldDesc();
  const ASTContext &ASTCtx = S.getASTContext();
  if (!D->isArray() || !First.isArrayElement()) {
    Size = ASTCtx.getTypeSizeInChars(D->getDataType(ASTCtx)).getQuantity();
    return N == 1;
  }
  Size = ASTCtx.getTypeSizeInChars(D->getElemQualType()).getQuantity();
  return uint64_t(First.getIndex()) + N <= First.getNumElems();
}

/// Whether the elements of the primitive array \p D are integers of 8 to 64
/// bits whose storage is all value bits (not a narrower bit-precise integer):
/// copied from and to raw memory as they are, without looking at each one's
/// type.
static bool plainIntegerElements(const Descriptor *D) {
  switch (D->getPrimType()) {
  case PT_Sint8:
  case PT_Uint8:
  case PT_Sint16:
  case PT_Uint16:
  case PT_Sint32:
  case PT_Uint32:
  case PT_Sint64:
  case PT_Uint64:
    return !D->getElemQualType()->isBitIntType();
  default:
    return false;
  }
}

/// Writes the initialized elements [Idx, Idx + N) of the array of plain
/// integers \p D at \p First, each \p Size bytes, to \p Dst.
static bool writePlainIntegers(const Pointer &First, const Descriptor *D,
                               uint64_t Idx, uint64_t N, uint64_t Size,
                               std::byte *Dst) {
  PtrView A = First.view().getArray();
  InitMapPtr &IM = A.getInitMap();
  bool All = IM.allInitialized();
  bool OK = true;
  BITCAST_TYPE_SWITCH_FIXED_SIZE(D->getPrimType(), {
    for (uint64_t I = 0; I != N && OK; ++I) {
      if (!All && (!IM.hasInitMap() || !IM->isElementInitialized(Idx + I)))
        continue;
      const T &V = *reinterpret_cast<const T *>(A.elemAddr(Idx + I));
      if (!V.isNumber())
        OK = false;
      else
        V.bitcastToMemory(Dst + I * Size);
    }
  });
  return OK;
}

/// Reads the elements [Idx, Idx + N) of the array of plain integers \p D at
/// \p First from \p Src, each \p Size bytes, and marks them initialized, as
/// initialize() on each one does.
static void readPlainIntegers(const Pointer &First, const Descriptor *D,
                              uint64_t Idx, uint64_t N, uint64_t Size,
                              const std::byte *Src) {
  PtrView A = First.view().getArray();
  BITCAST_TYPE_SWITCH_FIXED_SIZE(D->getPrimType(), {
    for (uint64_t I = 0; I != N; ++I)
      *reinterpret_cast<T *>(A.elemAddr(Idx + I)) =
          T::bitcastFromMemory(Src + I * Size, T::bitWidth());
  });
  InitMapPtr &IM = A.getInitMap();
  if (IM.allInitialized())
    return;
  if (Idx == 0 && N == D->getNumElems()) {
    IM.noteAllInitialized();
    return;
  }
  if (!IM.hasInitMap())
    IM.setInitMap(new InitMap(D->getNumElems()));
  for (uint64_t I = 0; I != N; ++I)
    if (IM->initializeElement(Idx + I)) {
      IM.noteAllInitialized();
      break;
    }
}

bool clang::interp::writeRangeToRaw(InterpState &S, const Pointer &P,
                                    uint64_t N, std::byte *Dst) {
  // An element of a composite array comes narrowed to the element.
  Pointer First = P.expand();
  uint64_t Size;
  if (N == 0)
    return true;
  if (!rangeOf(S, First, N, Size))
    return false;
  const Descriptor *D = First.getFieldDesc();
  if (!D->isArray() || !First.isArrayElement())
    return writeObjectToRaw(S, First, Dst);
  uint64_t Idx = First.getIndex();
  if (D->isPrimitiveArray() && plainIntegerElements(D))
    return writePlainIntegers(First, D, Idx, N, Size, Dst);
  if (D->isPrimitiveArray()) {
    PrimType T = D->getPrimType();
    PtrView V = First.view();
    for (uint64_t I = 0; I != N; ++I) {
      PtrView E = V.atIndex(Idx + I);
      if (E.isInitialized() && !writePrimitiveToRaw(S, E, T, Dst + I * Size))
        return false;
    }
    return true;
  }
  for (uint64_t I = 0; I != N; ++I)
    if (!writeObjectToRaw(S, First.atIndex(Idx + I).narrow(), Dst + I * Size))
      return false;
  return true;
}

bool clang::interp::readRangeFromRaw(InterpState &S, const std::byte *Src,
                                     const Pointer &P, uint64_t N) {
  Pointer First = P.expand();
  uint64_t Size;
  if (N == 0)
    return true;
  if (!rangeOf(S, First, N, Size))
    return false;
  const Descriptor *D = First.getFieldDesc();
  if (!D->isArray() || !First.isArrayElement())
    return readObjectFromRaw(S, Src, First);
  uint64_t Idx = First.getIndex();
  if (D->isPrimitiveArray() && plainIntegerElements(D)) {
    readPlainIntegers(First, D, Idx, N, Size, Src);
    return true;
  }
  if (D->isPrimitiveArray()) {
    PrimType T = D->getPrimType();
    Bits Width(S.getASTContext().getTypeSize(D->getElemQualType()));
    PtrView V = First.view();
    for (uint64_t I = 0; I != N; ++I)
      if (!readPrimitiveFromRaw(S, Src + I * Size, V.atIndex(Idx + I), T,
                                Width))
        return false;
    return true;
  }
  for (uint64_t I = 0; I != N; ++I)
    if (!readObjectFromRaw(S, Src + I * Size, First.atIndex(Idx + I).narrow()))
      return false;
  return true;
}
