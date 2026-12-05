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

#include <credence/error.h>        // for credence_assert
#include <credence/object/frame.h> // for Function
#include <credence/object/table.h> // for Object_Table
#include <credence/types.h>        // for Typed_RValue, get_unary_operator
#include <matchit.h>               // for pattern, PatternHelper, match
#include <string_view>             // for string_view

namespace credence::ir::assignment {

namespace m = matchit;

/**
 * @brief Insert the typed value of an assignment that isn't a temporary,
 * a pointer, or a vector
 *
 * A unary or binary expression is typed from its operands, anything else
 * is a typed rvalue
 */
void insert_value(Context& context,
    LValue const& lhs,
    RValue const& rhs,
    RValue const& unary_operator)
{
    type::Typed_RValue rvalue_symbol = type::NULL_RVALUE_LITERAL;

    if (type::is_unary_expression(rhs))
        rvalue_symbol = get_typed_rvalue_from_unary_expression(
            context, lhs, rhs, type::get_unary_operator(rhs));

    if (type::is_binary_expression(rhs))
        rvalue_symbol = type::Typed_RValue{ rhs, "word", sizeof(void*) };

    if (rvalue_symbol == type::NULL_RVALUE_LITERAL and unary_operator.empty())
        rvalue_symbol = type::get_typed_rvalue_from_string(rhs);
    if (rvalue_symbol == type::NULL_RVALUE_LITERAL and
        type::is_unary_expression(unary_operator))
        rvalue_symbol = get_typed_rvalue_from_unary_expression(
            context, lhs, rhs, unary_operator);

    credence_assert(rvalue_symbol != type::NULL_RVALUE_LITERAL);

    context.frame.locals.set_symbol_by_name(lhs, rvalue_symbol);

    context.objects.data().insert(rvalue_symbol);
}

/**
 * @brief Assign left-hand-side lvalue to rvalue or rvalue reference
 *
 * A parameter has no storage in the table, so its value is a word
 */
void insert_scalar_symbol(Context& context,
    LValue const& lhs,
    LValue const& rhs)
{
    auto& frame = context.frame;
    auto& locals = frame.locals;
    if (frame.is_parameter(rhs) and not locals.is_defined(rhs)) {
        locals.set_symbol_by_name(lhs, { rhs, "word", sizeof(void*) });
        return;
    }
    locals.set_symbol_by_name(lhs, locals.get_symbol_by_name(rhs));
}

/**
 * @brief Get the typed rvalue of a unary expression from its lvalue in the
 * current frame
 *
 *  Examples:
 *
 *    a = 5;
 *
 *    --a    // (5:int:4)
 *    a++    // (5:int:4)
 *    +a     // (5:int:4)
 */
type::Typed_RValue get_typed_rvalue_from_unary_expression(Context& context,
    LValue const& lvalue,
    RValue const& rvalue,
    std::string_view unary_operator)
{
    auto& locals = context.frame.locals;

    return m::match(unary_operator)(
        m::pattern | "*" =
            [&] {
                insert_pointer_or_vector(context, lvalue, rvalue);
                return type::Typed_RValue{ rvalue, "word", sizeof(void*) };
            },
        m::pattern | "&" =
            [&] {
                locals.set_symbol_by_name(lvalue, rvalue);
                return type::Typed_RValue{ lvalue, "word", sizeof(void*) };
            },
        m::pattern | "+" =
            [&] {
                return get_typed_rvalue_from_integral_unary(context, lvalue);
            },

        m::pattern | "-" =
            [&] {
                return get_typed_rvalue_from_integral_unary(context, lvalue);
            },

        m::pattern | "++" =
            [&] {
                return get_typed_rvalue_from_integral_unary(context, lvalue);
            },

        m::pattern | "--" =
            [&] {
                return get_typed_rvalue_from_integral_unary(context, lvalue);
            },

        m::pattern | "~" =
            [&] {
                return get_typed_rvalue_from_integral_unary(context, lvalue);
            },

        m::pattern | m::_ = [&] { return locals.get_symbol_by_name(lvalue); });
}

/**
 * @brief Get the typed rvalue of a numeric unary expression, from a
 * temporary, a parameter, or a local
 */
type::Typed_RValue get_typed_rvalue_from_integral_unary(Context& context,
    RValue const& lvalue)
{
    auto& frame = context.frame;
    auto& locals = frame.locals;
    auto rvalue = type::get_unary_rvalue_reference(lvalue);

    if (frame.temporary.contains(lvalue))
        return type::get_typed_rvalue_from_string(
            type::get_unary_rvalue_reference(frame.temporary[lvalue]));
    if (frame.is_parameter(rvalue) and not locals.is_defined(rvalue))
        return type::Typed_RValue{ rvalue, "word", sizeof(void*) };

    auto symbol = locals.get_symbol_by_name(rvalue);
    if (symbol.type != "word")
        return symbol;

    auto symbol_value = symbol.value;
    if (type::is_unary_expression(symbol_value)) {
        auto rhs = type::get_unary_rvalue_reference(symbol_value);
        return locals.is_defined(rhs) ? locals.get_symbol_by_name(rhs)
                                      : type::get_typed_rvalue_from_string(rhs);
    }
    return symbol;
}

} // namespace credence::ir::assignment
