/*****************************************************************************
 * Copyright (c) Jahan Addison
 *
 * This software is dual-licensed under the Apache License, Version 2.0 or
 * the GNU General Public License, Version 3.0 or later.
 *
 * You may use this work, in part or in whole, under the terms of either
 * license.
 *
 * See the LICENSE.Apache-v2 and LICENSE.GPL-v3 files in the project root
 * for the full text of these licenses.
 ****************************************************************************/

#pragma once

#include <credence/ir/instruction.h>        // for Quadruple
#include <credence/language/hir/analyzer.h> // for Object_Table_PTR
#include <credence/map.h>                   // for Ordered_Map
#include <credence/object/table.h>          // for Object_Table, Function
#include <credence/types.h>                 // for Typed_RValue, Label, Size
#include <credence/util.h> // for CREDENCE_PRIVATE_UNLESS_TESTED
#include <utility>         // for move

/****************************************************************************
 * IR Assignment Inserter
 *
 * Decomposes each assignment of the IR, a MOV, and inserts its typed value
 * into the frame of the function under visit - a local, a temporary, a
 * pointer, or an element of a vector - with the literals of the data section.
 *
 *  Example:
 *
 *    main() {
 *      auto x, arr[3];
 *      x = 10;
 *      arr[0] = x;
 *    }
 *
 *  Becomes:
 *
 *    functions["main"] -> { locals: {x: (10:int:4)} }
 *    vectors["arr"]    -> { size: 3, data: {"0": (10:int:4)} }
 *
 ****************************************************************************/

namespace credence::ir {

using Object_Table_PTR = language::hir::Object_Table_PTR;

/**
 * @brief Check if an rvalue is one literal as a typed rvalue
 *
 * A binary expression of two literals is also in parentheses, so a literal's
 * opening parenthesis must close at its end. A parenthesis or space in a string
 * literal is part of the string.
 *
 *  Examples:
 *
 *    is_single_typed_rvalue("(\"m is %d\":string:7)")   // true
 *    is_single_typed_rvalue("(2:int:4) + (3:int:4)")    // false
 */
constexpr bool is_single_typed_rvalue(RValue const& rvalue)
{
    if (!type::is_typed_rvalue(rvalue))
        return false;
    bool quoted{ false };
    int depth{ 0 };
    for (std::size_t i = 0; i < rvalue.size(); i++) {
        if (rvalue[i] == '"' and (i == 0 or rvalue[i - 1] != '\\'))
            quoted = not quoted;
        else if (quoted)
            continue;
        else if (rvalue[i] == '(')
            depth++;
        else if (rvalue[i] == ')' and --depth == 0 and i + 1 != rvalue.size())
            return false;
    }
    return true;
}

/**
 * @brief Inserter of each IR assignment into the frame under visit
 */
class Assignment_Inserter
{
  public:
    explicit Assignment_Inserter(Object_Table_PTR objects)
        : objects_(std::move(objects))
    {
    }

  public:
    void insert(Quadruple const& instruction);

  public:
    /**
     * @brief Set the function under visit, or clear it between functions
     */
    inline void set_stack_frame(Label const& symbol) { frame_symbol_ = symbol; }
    inline void clear_stack_frame() { frame_symbol_.clear(); }

    constexpr bool is_stack_frame() const { return not frame_symbol_.empty(); }
    constexpr Label const& get_frame_symbol() const { return frame_symbol_; }
    object::Function& get_stack_frame();
    Object_Table_PTR& get_objects() { return objects_; }

    // clang-format off
  CREDENCE_PRIVATE_UNLESS_TESTED:
    type::Typed_RValue from_integral_unary_expression(RValue const& lvalue);
    void from_temporary_reassignment(LValue const& lhs, LValue const& rhs);
    void from_temporary_assignment(LValue const& lhs, LValue const& rhs);
    type::Typed_RValue from_rvalue_unary_expression(LValue const& lvalue,
        RValue const& rvalue,
        type::RValue_Reference unary_operator);
    void from_scaler_symbol_assignment(LValue const& lhs, LValue const& rhs);
    void from_pointer_or_vector_assignment(LValue const& lhs,
        LValue const& rhs);

  CREDENCE_PRIVATE_UNLESS_TESTED:
    void insert_pointer_or_vector_lvalue(LValue const& lvalue,
        RValue const& rvalue);
    void insert_pointer(LValue const& lvalue, RValue const& rvalue);
    void insert_trivial_vector(LValue const& lvalue, RValue const& rvalue);
    void insert_vector(LValue const& lvalue, RValue const& rvalue);
    void insert_dereference(LValue const& lvalue, RValue const& rvalue);
    bool is_trivial_vector_assignment(LValue const& lhs, LValue const& rhs);

  CREDENCE_PRIVATE_UNLESS_TESTED:
    Object_Table_PTR objects_;
    // the function under visit, empty between functions
    Label frame_symbol_{};
    // the size of each function's assigned locals
    Ordered_Map<Label, type::semantic::Size> allocations{};
    // clang-format on
};

} // namespace credence::ir
