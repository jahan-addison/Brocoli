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

#include <credence/object/frame.h> // for Function, local_contains
#include <credence/object/table.h> // for Object_Table, Vector
#include <credence/types.h>        // for from_decay_offset, from_lvalue_offset
#include <matchit.h>               // for pattern, PatternHelper, match

namespace credence::ir::assignment {

namespace m = matchit;

/**
 * @brief Insert trivial vectors, i.e. vectors with one element
 */
void insert_trivial_vector(Context& context,
    LValue const& lvalue,
    RValue const& rvalue)
{
    auto vector_contains = [&](LValue const& label) {
        return context.objects.vector_contains(label);
    };
    auto local_contains = [&](LValue const& label) {
        return object::local_contains(label, context.frame);
    };
    auto& locals = context.frame.locals;
    m::match(lvalue, rvalue)(
        m::pattern | m::ds(m::app(vector_contains, true),
                         m::app(vector_contains, true)) =
            [&] {
                auto value = context.objects.get_vector(rvalue).data["0"];
                context.objects.get_vector(lvalue).data["0"] = std::move(value);
            },
        m::pattern |
            m::ds(m::app(vector_contains, true), m::app(local_contains, true)) =
            [&] {
                context.objects.get_vector(lvalue).data["0"] =
                    locals.get_symbol_by_name(rvalue);
            },
        m::pattern |
            m::ds(m::app(local_contains, true), m::app(vector_contains, true)) =
            [&] {
                locals.set_symbol_by_name(
                    lvalue, context.objects.get_vector(rvalue).data["0"]);
            });
}

/**
 * @brief Insert an assignment from a vector to an lvalue or vice-versa
 */
void insert_vector(Context& context, LValue const& lvalue, RValue const& rvalue)
{
    auto& frame = context.frame;
    auto& locals = frame.locals;
    RValue lvalue_offset{ "0" };
    RValue rvalue_offset{ "0" };
    auto vector_contains = [&](LValue const& label) {
        return context.objects.vector_contains(label);
    };
    auto local_contains = [&](LValue const& label) {
        return object::local_contains(label, context.frame);
    };

    auto lvalue_direct = m::match(lvalue)(
        m::pattern | m::app(object::is_vector_lvalue, true) =
            [&] {
                lvalue_offset = type::from_decay_offset(lvalue);
                return type::from_lvalue_offset(lvalue);
            },
        m::pattern | m::_ = [&] { return lvalue; });

    auto rvalue_direct = m::match(rvalue)(
        m::pattern | m::app(object::is_vector_lvalue, true) =
            [&] {
                rvalue_offset = type::from_decay_offset(rvalue);
                return type::from_lvalue_offset(rvalue);
            },
        m::pattern | m::_ = [&] { return rvalue; });

    m::match(lvalue_direct, rvalue_direct)(
        m::pattern | m::ds(m::app(vector_contains, true),
                         m::app(vector_contains, true)) =
            [&] {
                // copy first, the left-hand-side may insert into the same
                // vector, e.g. `v[1] = v[0]`
                auto value = context.objects.get_vector(rvalue_direct)
                                 .data[rvalue_offset];
                context.objects.get_vector(lvalue_direct).data[lvalue_offset] =
                    std::move(value);
            },
        m::pattern |
            m::ds(m::app(vector_contains, true), m::app(local_contains, true)) =
            [&] {
                context.objects.get_vector(lvalue_direct).data[lvalue_offset] =
                    locals.get_symbol_by_name(rvalue_direct);
            },
        m::pattern |
            m::ds(m::app(local_contains, true), m::app(vector_contains, true)) =
            [&] {
                if (locals.is_defined(rvalue_offset))
                    rvalue_offset = type::get_value_from_typed_rvalue(
                        context.objects.get_rvalue_at_lvalue_object_storage(
                            rvalue_offset, frame));
                auto& vector = context.objects.get_vector(rvalue_direct);
                if (vector.data.empty())
                    return;
                // an offset not known at compile time, e.g. `x[errno]`,
                // resolves to the vector's first element type
                if (!vector.data.contains(rvalue_offset))
                    rvalue_offset = vector.data.first().first;
                locals.set_symbol_by_name(
                    lvalue_direct, vector.data.at(rvalue_offset));
            },
        m::pattern | m::_ = [&] {});
}

/**
 * @brief Check if the left-hand-side or right-hand-side is a trivial vector
 */
bool is_trivial_vector_assignment(Context& context,
    LValue const& lhs,
    LValue const& rhs)
{
    return (context.objects.vector_contains(lhs) and
               context.objects.get_vector(lhs).data.size() == 1) or
           (context.objects.vector_contains(rhs) and
               context.objects.get_vector(rhs).data.size() == 1);
}

} // namespace credence::ir::assignment
