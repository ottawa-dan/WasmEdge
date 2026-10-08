// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright The WasmEdge Authors

#pragma once

#include "debuginfo/dwarf_die.h"

#include <llvm/DebugInfo/DWARF/DWARFDie.h>
#include <llvm/IR/DIBuilder.h>
#include <llvm/IR/DebugInfoMetadata.h>
#include <llvm/IR/LLVMContext.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace WasmEdge::LLVM::DebugInfo {

struct UnitState {
  std::unique_ptr<llvm::DIBuilder> DB;
  llvm::DICompileUnit *CU = nullptr;
};

llvm::DIFile *fileFor(UnitState &S, llvm::StringRef Path,
                      llvm::StringRef Dir) noexcept;

/// The file of the compile unit U.
llvm::DIFile *unitFile(UnitState &S, llvm::DWARFUnit &U) noexcept;

/// The file that declares D, or the file of its own compile unit, so a type
/// gets the same file whichever unit translates it first.
llvm::DIFile *file(UnitState &S, DWARFDie D) noexcept;

class TypeTranslator {
public:
  /// UnitOf gives the state of the compile unit that holds a DIE. A type
  /// gets the file and the scope of that unit, whichever unit needs it first.
  /// Without UnitOf, a type gets the unit of its caller. A type of a type
  /// unit, and a type without a file or a scope, also gets the unit of its
  /// first caller, and later callers share it. SubprogramOf gives the
  /// subprogram of a DW_TAG_subprogram DIE, or null. A type inside a
  /// function gets that subprogram as its scope. Without SubprogramOf, or
  /// without a subprogram, it gets the compile unit.
  TypeTranslator(
      llvm::LLVMContext &Ctx, uint32_t PointerBits,
      std::function<UnitState &(DWARFDie)> UnitOf = {},
      std::function<llvm::DISubprogram *(DWARFDie)> SubprogramOf = {}) noexcept
      : Ctx(Ctx), PointerBits(PointerBits), UnitOf(std::move(UnitOf)),
        SubprogramOf(std::move(SubprogramOf)) {}

  /// The size of a native pointer on the target.
  uint32_t pointerBits() const noexcept { return PointerBits; }

  llvm::DIType *variableType(UnitState &S, DWARFDie Var) noexcept;

  llvm::DIScope *namespaceScope(UnitState &S, DWARFDie D) noexcept;

  llvm::DIType *uchar(UnitState &S) noexcept;

  llvm::DIType *type(UnitState &S, DWARFDie D) noexcept;

  /// The scope of a DIE: its namespace, its struct, class, or union, the
  /// function that holds it, or the compile unit.
  llvm::DIScope *typeScope(UnitState &S, DWARFDie D) noexcept;

  /// The signature of D. For the Declaration of a method, each type inside
  /// D becomes an unspecified type "auto".
  llvm::DISubroutineType *subroutine(UnitState &S, DWARFDie D,
                                     bool Declaration = false) noexcept;

  /// A placeholder for the signature of the subprogram D. A type inside D
  /// can be in the signature and needs the subprogram as its scope, so the
  /// caller creates the subprogram with the placeholder first. The
  /// placeholder becomes the signature in completePending.
  llvm::DISubroutineType *signature(UnitState &S, DWARFDie D) noexcept;

  /// Whether the signature of the subprogram D refers to a type inside D,
  /// also through a pointer or a member. LLVM 21 and older emit the
  /// definition again when the declaration of D refers to such a type.
  bool usesLocalType(DWARFDie D) noexcept;

  /// A placeholder like signature, for the class member that declares the
  /// method D. A type inside D becomes an unspecified type "auto", as for a
  /// deduced return type.
  llvm::DISubroutineType *declarationSignature(UnitState &S,
                                               DWARFDie D) noexcept;

  /// Completes the pending pointers and signatures, unless a type is in
  /// translation. The outermost translation then completes them.
  void completePending() noexcept;

  /// The member that declares the static data member Decl in its translated
  /// class, or null.
  llvm::DIDerivedType *staticMemberDeclaration(UnitState &S,
                                               DWARFDie Decl) noexcept;

private:
  struct PendingPointer {
    UnitState *S;
    llvm::DICompositeType *T;
    DWARFDie Pointee;
  };

  struct PendingSignature {
    UnitState *S;
    DWARFDie D;
    llvm::TempDISubroutineType Placeholder;
    bool Declaration;
  };

  llvm::DIType *uint32(UnitState &S) noexcept;

  /// Whether the type T, or a type that the translation of T refers to, is
  /// inside the subprogram Fn. A walk that is too long counts as inside.
  bool localTo(DWARFDie Fn, DWARFDie T) noexcept;

  /// The state of the compile unit that holds D, or S for a DIE of a type
  /// unit.
  UnitState &owner(UnitState &S, DWARFDie D) noexcept;

  /// The state that builds the type D: owner(S, D) for a type that has a
  /// file or a scope, and S for any other type.
  UnitState &typeOwner(UnitState &S, DWARFDie D) noexcept;

  llvm::DIType *buildType(UnitState &S, DWARFDie D) noexcept;

  llvm::DIType *opaque(UnitState &S, uint64_t Size) noexcept;

  llvm::DIType *funcRef(UnitState &S) noexcept;

  llvm::DIType *wasmPointer(UnitState &S, DWARFDie D) noexcept;

  std::string pointerName(DWARFDie Pointee);

  void completePointer(UnitState &S, llvm::DICompositeType *T,
                       DWARFDie Pointee) noexcept;

  /// Gives null for a member whose offset cannot be read, so that no member
  /// shows at a wrong place.
  llvm::DIDerivedType *member(UnitState &S, llvm::DIScope *Scope,
                              DWARFDie C) noexcept;

  /// Gives null if one variant cannot be represented. Leaving out only that
  /// variant would let a default variant match its values.
  llvm::Metadata *variantPart(UnitState &S, llvm::DIScope *Scope,
                              DWARFDie VP) noexcept;

  llvm::DIDerivedType *staticMember(UnitState &S, llvm::DIScope *Scope,
                                    DWARFDie C) noexcept;

  llvm::DIType *composite(UnitState &S, DWARFDie D) noexcept;

  llvm::DIType *enumeration(UnitState &S, DWARFDie D) noexcept;

  llvm::DIType *array(UnitState &S, DWARFDie D) noexcept;

  llvm::LLVMContext &Ctx;
  uint32_t PointerBits;
  std::function<UnitState &(DWARFDie)> UnitOf;
  std::function<llvm::DISubprogram *(DWARFDie)> SubprogramOf;
  std::unordered_map<uint64_t, llvm::DIType *> Types;
  std::unordered_map<std::string, uint64_t> PointerNames;
  /// The synthetic pointer types of each compile unit, by the key of their
  /// pointee. Pointers to the same pointee share one layout and one name.
  static constexpr uint64_t VoidPointeeKey = UINT64_MAX;
  static constexpr uint64_t FuncRefKey = UINT64_MAX - 1;
  std::map<std::pair<uintptr_t, uint64_t>, llvm::DIType *> PointerTypes;
  std::unordered_map<uint64_t, llvm::DIScope *> Namespaces;
  std::unordered_map<uint64_t, llvm::DIDerivedType *> StaticMembers;
  /// The results of localTo, by the keys of the subprogram and the type.
  std::map<std::pair<uint64_t, uint64_t>, bool> LocalTypes;
  std::vector<PendingPointer> PendingPointers;
  std::vector<PendingSignature> PendingSignatures;
  uint32_t TypeDepth = 0;
};

} // namespace WasmEdge::LLVM::DebugInfo
