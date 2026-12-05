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

#include <credence/object/frame.h> // for Function, is_pointer
#include <credence/object/table.h> // for Object_Table
#include <credence/types.h>        // for get_unary_operator, is_typed_rvalue
#include <credence/util.h>         // for contains

namespace credence::ir::assignment {

/**
 * @brief Pointer or vector assignment of LValues
 *
 *  Examples:
 *
 *     auto *k, m, *z
 *     k = &m;
 *     k = z;
 *     array[2] = m;
 *     array[1] = array[2]
 *     m = array[2];
 *     k = &array[2];
 */
void insert_pointer_or_vector(Context& context,
    LValue const& lvalue,
    RValue const& rvalue)
{
    // the right-hand-side is a vector offset, `m = v[2];` or `k = &v[2];`
    if (util::contains(rvalue, "[")) {
        insert_pointer_or_vector_lvalue(context, lvalue, rvalue);
        return;
    }
    // the left-hand-side is a vector offset, `v[2] = m;`
    if (util::contains(lvalue, "[")) {
        auto lhs_lvalue = type::from_lvalue_offset(lvalue);
        auto offset = type::from_decay_offset(lvalue);
        if (type::is_typed_rvalue(rvalue)) {
            auto value = type::get_typed_rvalue_from_string(rvalue);
            context.objects.data().insert(value);
            if (context.objects.vector_contains(lhs_lvalue))
                context.objects.get_vector(lhs_lvalue).data[offset] =
                    std::move(value);
        }
        return;
    }
    // a literal assigned to a global, `ratio = 2.5;`, goes in the data section
    if (context.objects.vector_contains(lvalue) and
        type::is_typed_rvalue(rvalue))
        context.objects.data().insert(
            type::get_typed_rvalue_from_string(rvalue));
    // the right-hand-side is an address-of rvalue, `k = &m;`
    if (rvalue.starts_with('&')) {
        context.frame.locals.set_symbol_by_name(
            lvalue, type::get_unary_rvalue_reference(rvalue));
        return;
    }
    insert_pointer_or_vector_lvalue(context, lvalue, rvalue);
}

/**
 * @brief Insert pointers and vectors, or scalars and dereferenced pointers
 */
void insert_pointer_or_vector_lvalue(Context& context,
    LValue const& lvalue,
    RValue const& rvalue)
{
    auto& locals = context.frame.locals;
    if (is_trivial_vector_assignment(context, lvalue, rvalue)) {
        insert_trivial_vector(context, lvalue, rvalue);
        return;
    }
    if ((object::is_pointer(lvalue, context.frame) or
            object::is_pointer(rvalue, context.frame)) and
        not type::is_dereference_expression(rvalue)) {
        insert_pointer(context, lvalue, rvalue);
        return;
    }
    if (type::is_dereference_expression(lvalue) or
        type::is_dereference_expression(rvalue)) {
        insert_dereference(context, lvalue, rvalue);
        return;
    }
    if (context.objects.is_vector(lvalue) or
        context.objects.is_vector(rvalue)) {
        insert_vector(context, lvalue, rvalue);
        return;
    }
    locals.set_symbol_by_name(lvalue, rvalue);
}

/**
 * @brief Insert pointer and address-of pointer assignments
 *
 * A pointer increment or decrement, `p++`, keeps the address it points to
 *
 *  Examples:
 *
 *    m = 5;
 *    z = &m;
 *
 *    k = &m;    // k points to m
 *    k = z;     // k is (5:int:4), the value z points to
 */
void insert_pointer(Context& context,
    LValue const& lvalue,
    RValue const& rvalue)
{
    auto& frame = context.frame;
    auto& locals = frame.locals;
    if (!locals.is_pointer(lvalue))
        return;
    // pointer to pointer
    if (locals.is_pointer(rvalue)) {
        locals.set_symbol_by_name(lvalue,
            type::get_typed_rvalue_as_string(
                context.objects.get_rvalue_at_lvalue_object_storage(
                    rvalue, frame)));
        return;
    }
    // pointer to address-of lvalue
    if (type::get_unary_operator(rvalue) == "&") {
        locals.set_symbol_by_name(lvalue, rvalue);
        return;
    }
    // pointer to string literal
    if (type::is_typed_rvalue_string(rvalue)) {
        context.objects.data().strings.insert(
            type::get_value_from_typed_rvalue(rvalue));
        locals.set_symbol_by_name(lvalue, rvalue);
        return;
    }
    // pointer to string storage in a vector
    if (context.objects.is_vector(rvalue) and
        type::get_type_from_typed_rvalue(
            context.objects.get_rvalue_at_lvalue_object_storage(
                rvalue, frame)) == "string")
        locals.set_symbol_by_name(lvalue, rvalue);
}

/**
 * @brief Insert the assignment of dereferenced lvalue pointers
 *
 * An assignment through a pointer, `*k = m`, sets the pointer's local to the
 * right-hand-side
 *
 *  Example:
 *
 *    *k = 6;    // k is (6:int:4)
 */
void insert_dereference(Context& context,
    LValue const& lvalue,
    RValue const& rvalue)
{
    auto& frame = context.frame;
    auto lhs_lvalue = type::get_unary_rvalue_reference(lvalue);
    // a pointer parameter's pointee has no storage in the table
    if (!type::is_dereference_expression(lvalue) and
        frame.is_parameter(type::get_unary_rvalue_reference(rvalue))) {
        frame.locals.set_symbol_by_name(lhs_lvalue, { rvalue, "word", 4UL });
        return;
    }
    frame.locals.set_symbol_by_name(lhs_lvalue, rvalue);
}

} // namespace credence::ir::assignment
