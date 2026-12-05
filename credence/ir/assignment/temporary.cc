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

#include <credence/object/frame.h> // for Function, lvalue_at_temporary_object_address
#include <credence/object/table.h> // for Object_Table
#include <credence/types.h>        // for Typed_RValue, is_unary_expression

namespace credence::ir::assignment {

/**
 * @brief Construct table entry for a temporary lvalue assignment
 */
void from_temporary_assignment(Context& context,
    LValue const& lhs,
    LValue const& rhs)
{
    auto& frame = context.frame;
    frame.temporary[lhs] = rhs;
    if (lhs.starts_with("_p"))
        frame.locals.set_symbol_by_name(lhs, rhs);
    // each literal operand of a binary expression is a data section literal
    if (is_single_typed_rvalue(rhs)) {
        context.objects.data().insert(type::get_typed_rvalue_from_string(rhs));
    } else if (type::is_binary_expression(rhs)) {
        auto [left, right, _] = type::from_rvalue_binary_expression(rhs);
        for (auto const& operand : { left, right })
            if (is_single_typed_rvalue(operand))
                context.objects.data().insert(
                    type::get_typed_rvalue_from_string(operand));
    }
}

/**
 * @brief Reassign table entry for a temporary lvalue assignment
 */
void from_temporary_reassignment(Context& context,
    LValue const& lhs,
    LValue const& rhs)
{
    auto& locals = context.frame.locals;
    auto rvalue =
        object::lvalue_at_temporary_object_address(rhs, context.frame);
    if (locals.is_pointer(lhs) and rvalue == "RET") {
        locals.set_symbol_by_name(lhs, "RET");
    }
    if (context.objects.is_vector_or_pointer(rvalue, context.frame)) {
        from_pointer_or_vector_assignment(context, lhs, rvalue);
        return;
    }
    if (!rvalue.empty()) {
        // resolve unary expression rvalue sizes
        if (type::is_unary_expression(rvalue)) {
            auto rvalue_reference = type::get_unary_rvalue_reference(rvalue);
            if (locals.is_defined(rvalue_reference)) {
                auto [_, type, size] =
                    locals.get_symbol_by_name(rvalue_reference);
                locals.set_symbol_by_name(lhs, { rvalue, type, size });
                return;
            }
            if (type::is_typed_rvalue(rvalue_reference)) {
                auto [_, type, size] =
                    type::get_typed_rvalue_from_string(rvalue_reference);
                locals.set_symbol_by_name(lhs, { rvalue, type, size });
                return;
            }
        }
        locals.set_symbol_by_name(lhs, { rvalue, "word", sizeof(void*) });
    } else
        locals.set_symbol_by_name(lhs, { rhs, "word", sizeof(void*) });
}

} // namespace credence::ir::assignment
