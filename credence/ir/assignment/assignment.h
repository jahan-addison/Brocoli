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

#include <credence/ir/instruction.h> // for Quadruple
#include <credence/object/table.h>   // for Object_Table, Function
#include <credence/types.h>          // for Typed_RValue, LValue, RValue
#include <cstddef>                   // for size_t
#include <cstdint>                   // for uint8_t

/****************************************************************************
 * IR Assignment
 *
 * Inserts the typed value of each MOV instruction into the current frame. An
 * assignment is classified by its operands, then inserted by the handler of
 * its kind, in a file for each kind, with string, float, and double literals
 * recorded for the data section.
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

namespace credence::ir::assignment {

/**
 * @brief Object table and stack frame of an assignment
 */
struct Context
{
    object::Object_Table& objects;
    object::Function& frame;
};

/**
 * @brief Kind of an assignment, by its operands
 */
enum class Kind : std::uint8_t
{
    TEMPORARY,
    TEMPORARY_REASSIGNMENT,
    POINTER_OR_VECTOR,
    SCALAR_SYMBOL,
    VALUE
};

Kind classify_assignment(Context& context,
    LValue const& lhs,
    RValue const& rhs,
    RValue const& unary_operator);

void insert(Context& context, Quadruple const& instruction);

// temporary
void from_temporary_assignment(Context& context,
    LValue const& lhs,
    LValue const& rhs);
void from_temporary_reassignment(Context& context,
    LValue const& lhs,
    LValue const& rhs);

// pointer
void from_pointer_or_vector_assignment(Context& context,
    LValue const& lvalue,
    RValue const& rvalue);
void insert_pointer_or_vector_lvalue(Context& context,
    LValue const& lvalue,
    RValue const& rvalue);
void insert_pointer(Context& context,
    LValue const& lvalue,
    RValue const& rvalue);
void insert_dereference(Context& context,
    LValue const& lvalue,
    RValue const& rvalue);

// vector
void insert_trivial_vector(Context& context,
    LValue const& lvalue,
    RValue const& rvalue);
void insert_vector(Context& context,
    LValue const& lvalue,
    RValue const& rvalue);
bool is_trivial_vector_assignment(Context& context,
    LValue const& lhs,
    LValue const& rhs);

// value
void from_value_assignment(Context& context,
    LValue const& lhs,
    RValue const& rhs,
    RValue const& unary_operator);
void from_scalar_symbol_assignment(Context& context,
    LValue const& lhs,
    LValue const& rhs);
type::Typed_RValue from_rvalue_unary_expression(Context& context,
    LValue const& lvalue,
    RValue const& rvalue,
    type::RValue_Reference unary_operator);
type::Typed_RValue from_integral_unary_expression(Context& context,
    RValue const& lvalue);

void from_union_tag_assignment(Context& context,
    LValue const& lhs,
    LValue const& rhs);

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

} // namespace credence::ir::assignment
