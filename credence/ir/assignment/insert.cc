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

#include <credence/ir/assignment/assignment.h>

#include <credence/ir/instruction.h> // for Quadruple, get_rvalue_from_mov_quadruple
#include <credence/object/table.h> // for Object_Table
#include <easyjson.h>              // for JSON
#include <tuple>                   // for get

namespace credence::ir::assignment {

/**
 * @brief Classify an assignment by its operands
 *
 *  * LValues that begin with `_t` or `_p` are temporaries or parameters
 *
 *  * A pointer, a vector, or an address-of on either side is a pointer or
 *    vector assignment
 *
 *  * A function's name on the right-hand-side is a scalar symbol
 *
 *  Examples:
 *
 *    _t1 = (5:int:4);    // TEMPORARY
 *    x = _t1;            // TEMPORARY_REASSIGNMENT
 *    k = &m;             // POINTER_OR_VECTOR
 *    x = (10:int:4);     // VALUE
 */
Kind classify_assignment(Context& context,
    LValue const& lhs,
    RValue const& rhs,
    RValue const& unary_operator)
{
    if (lhs.starts_with("_t") or lhs.starts_with("_p"))
        return Kind::TEMPORARY;
    if (rhs.starts_with("_t") or rhs.starts_with("_p"))
        return Kind::TEMPORARY_REASSIGNMENT;
    if (context.objects.is_vector_or_pointer(lhs, context.frame) or
        context.objects.is_vector_or_pointer(rhs, context.frame) or
        unary_operator == "&")
        return Kind::POINTER_OR_VECTOR;
    if (context.objects.hoisted_symbols().has_key(rhs))
        return Kind::SCALAR_SYMBOL;
    return Kind::VALUE;
}

/**
 * @brief Deconstruct assignment instructions into each
 * type and populate function frame stack in the table
 *
 * Each assignment is classified, then inserted by the handler of its kind
 */
void insert(Context& context, Quadruple const& instruction)
{
    LValue lhs = std::get<1>(instruction);
    auto [rhs, unary_operator] = get_rvalue_from_mov_quadruple(instruction);
    switch (classify_assignment(context, lhs, rhs, unary_operator)) {
        case Kind::TEMPORARY:
            from_temporary_assignment(context, lhs, rhs);
            break;
        case Kind::TEMPORARY_REASSIGNMENT:
            from_temporary_reassignment(context, lhs, rhs);
            break;
        case Kind::POINTER_OR_VECTOR:
            from_pointer_or_vector_assignment(context, lhs, rhs);
            break;
        case Kind::SCALAR_SYMBOL:
            from_scalar_symbol_assignment(context, lhs, rhs);
            break;
        case Kind::VALUE:
            from_value_assignment(context, lhs, rhs, unary_operator);
            break;
    }
}

} // namespace credence::ir::assignment
