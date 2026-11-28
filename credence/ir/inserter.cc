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

#include <credence/ir/inserter.h>

#include <algorithm>                 // for find_if
#include <credence/error.h>          // for credence_assert
#include <credence/ir/instruction.h> // for Quadruple, get_rvalue_from_mov_qaudruple
#include <credence/object/table.h> // for Object_Table, Function, LValue
#include <credence/symbol.h>       // for Symbol_Table
#include <credence/types.h>        // for get_typed_rvalue_from_string
#include <credence/util.h>         // for contains, str_trim_ws
#include <easyjson.h>              // for JSON
#include <fmt/format.h>            // for format
#include <matchit.h>               // for pattern, PatternHelper, match
#include <string>                  // for basic_string, string
#include <string_view>             // for basic_string_view, string_view
#include <tuple>                   // for get
#include <utility>                 // for pair

namespace credence::ir {

namespace m = matchit;

/**
 * @brief Deconstruct assignment instructions into each
 * type and populate function frame stack in the table
 *
 *  * LValues that begin with `_t` or `_p` are temporaries or parameters
 *
 *  * Unwind unary and binary operator expressions into ITA operands
 *
 *  Then assign symbols to the table and allocate them as a local on the
 *  frame stack
 */
void Assignment_Inserter::insert(Quadruple const& instruction)
{
    LValue lhs = std::get<1>(instruction);
    auto rvalue = get_rvalue_from_mov_qaudruple(instruction);
    RValue rhs = rvalue.first;
    auto& frame = get_stack_frame();

    if (lhs.starts_with("_t") or lhs.starts_with("_p")) {
        from_temporary_assignment(lhs, rhs);
        return;
    }
    if (is_stack_frame() and (rhs.starts_with("_t") or rhs.starts_with("_p"))) {
        from_temporary_reassignment(lhs, rhs);
        return;
    }
    if (objects_->is_vector_or_pointer(lhs, get_stack_frame()) or
        objects_->is_vector_or_pointer(rhs, get_stack_frame()) or
        rvalue.second == "&") {
        from_pointer_or_vector_assignment(lhs, rhs);
        return;
    }
    if (objects_->hoisted_symbols().has_key(rhs)) {
        from_scaler_symbol_assignment(lhs, rhs);
        return;
    }

    type::Typed_RValue rvalue_symbol = type::NULL_RVALUE_LITERAL;

    if (type::is_unary_expression(rhs))
        rvalue_symbol = from_rvalue_unary_expression(
            lhs, rhs, type::get_unary_operator(rhs));

    if (type::is_binary_expression(rhs))
        rvalue_symbol = type::Typed_RValue{ rhs, "word", sizeof(void*) };

    if (rvalue_symbol == type::NULL_RVALUE_LITERAL and rvalue.second.empty())
        rvalue_symbol = type::get_typed_rvalue_from_string(rhs);
    if (rvalue_symbol == type::NULL_RVALUE_LITERAL and
        type::is_unary_expression(rvalue.second))
        rvalue_symbol = from_rvalue_unary_expression(lhs, rhs, rvalue.second);

    credence_assert(rvalue_symbol != type::NULL_RVALUE_LITERAL);

    frame.locals.set_symbol_by_name(lhs, rvalue_symbol);
    allocations[frame_symbol_] += rvalue_symbol.size;

    objects_->data().insert(rvalue_symbol);
}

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
void Assignment_Inserter::from_pointer_or_vector_assignment(
    LValue const& lvalue,
    RValue const& rvalue)
{
    auto& locals = get_stack_frame().locals;

    // the right-hand-side is a vector offset, `m = v[2];` or `k = &v[2];`
    if (util::contains(rvalue, "[")) {
        insert_pointer_or_vector_lvalue(lvalue, rvalue);
        return;
    }
    // the left-hand-side is a vector offset, `v[2] = m;`
    if (util::contains(lvalue, "[")) {
        auto lhs_lvalue = type::from_lvalue_offset(lvalue);
        auto offset = type::from_decay_offset(lvalue);
        if (type::is_typed_rvalue(rvalue)) {
            auto value = type::get_typed_rvalue_from_string(rvalue);
            objects_->data().insert(value);
            if (objects_->vector_contains(lhs_lvalue))
                objects_->get_vector(lhs_lvalue).data[offset] =
                    std::move(value);
        }
        return;
    }
    // a literal assigned to a global, `ratio = 2.5;`, goes in the data section
    if (objects_->vector_contains(lvalue) and type::is_typed_rvalue(rvalue))
        objects_->data().insert(type::get_typed_rvalue_from_string(rvalue));
    // the right-hand-side is an address-of rvalue, `k = &m;`
    if (rvalue.starts_with('&')) {
        locals.set_symbol_by_name(
            lvalue, type::get_unary_rvalue_reference(rvalue));
        return;
    }
    insert_pointer_or_vector_lvalue(lvalue, rvalue);
}

/**
 * @brief Bind pointers and vectors, or scalers and dereferenced pointers
 */
void Assignment_Inserter::insert_pointer_or_vector_lvalue(LValue const& lvalue,
    RValue const& rvalue)
{
    auto& locals = get_stack_frame().locals;
    if (is_trivial_vector_assignment(lvalue, rvalue)) {
        insert_trivial_vector(lvalue, rvalue);
        return;
    }
    if ((object::is_pointer(lvalue, get_stack_frame()) or
            object::is_pointer(rvalue, get_stack_frame())) and
        not type::is_dereference_expression(rvalue)) {
        insert_pointer(lvalue, rvalue);
        return;
    }
    if (type::is_dereference_expression(lvalue) or
        type::is_dereference_expression(rvalue)) {
        insert_dereference(lvalue, rvalue);
        return;
    }
    if (objects_->is_vector(lvalue) or objects_->is_vector(rvalue)) {
        insert_vector(lvalue, rvalue);
        return;
    }
    locals.set_symbol_by_name(lvalue, rvalue);
}

/**
 * @brief Bind pointer and address-of pointer assignments
 *
 * A pointer increment or decrement, `p++`, keeps the address it points to
 */
void Assignment_Inserter::insert_pointer(LValue const& lvalue,
    RValue const& rvalue)
{
    auto& frame = get_stack_frame();
    auto& locals = frame.locals;
    if (!locals.is_pointer(lvalue))
        return;
    // pointer to pointer
    if (locals.is_pointer(rvalue)) {
        locals.set_symbol_by_name(lvalue,
            type::get_typed_rvalue_as_string(
                objects_->get_rvalue_at_lvalue_object_storage(rvalue, frame)));
        return;
    }
    // pointer to address-of lvalue
    if (type::get_unary_operator(rvalue) == "&") {
        locals.set_symbol_by_name(lvalue, rvalue);
        return;
    }
    // pointer to string literal
    if (type::is_typed_rvalue_string(rvalue)) {
        objects_->data().strings.insert(
            type::get_value_from_typed_rvalue(rvalue));
        locals.set_symbol_by_name(lvalue, rvalue);
        return;
    }
    // pointer to string storage in a vector
    if (objects_->is_vector(rvalue) and
        type::get_type_from_typed_rvalue(
            objects_->get_rvalue_at_lvalue_object_storage(rvalue, frame)) ==
            "string")
        locals.set_symbol_by_name(lvalue, rvalue);
}

/**
 * @brief Bind trivial vectors, or vectors with one element
 */
void Assignment_Inserter::insert_trivial_vector(LValue const& lvalue,
    RValue const& rvalue)
{
    auto vector_contains = [&](LValue const& label) {
        return objects_->vector_contains(label);
    };
    auto local_contains = [&](LValue const& label) {
        return object::local_contains(label, get_stack_frame());
    };
    auto& locals = get_stack_frame().locals;
    m::match(lvalue, rvalue)(
        m::pattern | m::ds(m::app(vector_contains, true),
                         m::app(vector_contains, true)) =
            [&] {
                auto value = objects_->get_vector(rvalue).data["0"];
                objects_->get_vector(lvalue).data["0"] = std::move(value);
            },
        m::pattern |
            m::ds(m::app(vector_contains, true), m::app(local_contains, true)) =
            [&] {
                objects_->get_vector(lvalue).data["0"] =
                    locals.get_symbol_by_name(rvalue);
            },
        m::pattern |
            m::ds(m::app(local_contains, true), m::app(vector_contains, true)) =
            [&] {
                locals.set_symbol_by_name(
                    lvalue, objects_->get_vector(rvalue).data["0"]);
            });
}

/**
 * @brief Bind an assignment from a vector to an lvalue or vice-versa
 */
void Assignment_Inserter::insert_vector(LValue const& lvalue,
    RValue const& rvalue)
{
    auto& frame = get_stack_frame();
    auto& locals = frame.locals;
    RValue lvalue_offset{ "0" };
    RValue rvalue_offset{ "0" };
    auto vector_contains = [&](LValue const& label) {
        return objects_->vector_contains(label);
    };
    auto local_contains = [&](LValue const& label) {
        return object::local_contains(label, get_stack_frame());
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
                auto value =
                    objects_->get_vector(rvalue_direct).data[rvalue_offset];
                objects_->get_vector(lvalue_direct).data[lvalue_offset] =
                    std::move(value);
            },
        m::pattern |
            m::ds(m::app(vector_contains, true), m::app(local_contains, true)) =
            [&] {
                objects_->get_vector(lvalue_direct).data[lvalue_offset] =
                    locals.get_symbol_by_name(rvalue_direct);
            },
        m::pattern |
            m::ds(m::app(local_contains, true), m::app(vector_contains, true)) =
            [&] {
                if (locals.is_defined(rvalue_offset))
                    rvalue_offset = type::get_value_from_typed_rvalue(
                        objects_->get_rvalue_at_lvalue_object_storage(
                            rvalue_offset, frame));
                auto& vector = objects_->get_vector(rvalue_direct);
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
 * @brief Bind the assignment of dereferenced lvalue pointers
 *
 * An assignment through a pointer, `*k = m`, binds the pointer to the
 * right-hand-side
 */
void Assignment_Inserter::insert_dereference(LValue const& lvalue,
    RValue const& rvalue)
{
    auto& frame = get_stack_frame();
    auto lhs_lvalue = type::get_unary_rvalue_reference(lvalue);
    // a pointer parameter's pointee has no storage in the table
    if (!type::is_dereference_expression(lvalue) and
        frame.is_parameter(type::get_unary_rvalue_reference(rvalue))) {
        frame.locals.set_symbol_by_name(lhs_lvalue, { rvalue, "word", 4UL });
        return;
    }
    frame.locals.set_symbol_by_name(lhs_lvalue, rvalue);
}

/**
 * @brief Either lhs or rhs are trivial vector assignments
 */
bool Assignment_Inserter::is_trivial_vector_assignment(LValue const& lhs,
    LValue const& rhs)
{
    return (objects_->vector_contains(lhs) and
               objects_->get_vector(lhs).data.size() == 1) or
           (objects_->vector_contains(rhs) and
               objects_->get_vector(rhs).data.size() == 1);
}

/**
 * @brief Parse the unary rvalue types into their operator and lvalue
 */
type::Typed_RValue Assignment_Inserter::from_rvalue_unary_expression(
    LValue const& lvalue,
    RValue const& rvalue,
    std::string_view unary_operator)
{
    auto& locals = get_stack_frame().locals;

    return m::match(unary_operator)(
        m::pattern | "*" =
            [&] {
                from_pointer_or_vector_assignment(lvalue, rvalue);
                return type::Typed_RValue{ rvalue, "word", sizeof(void*) };
            },
        m::pattern | "&" =
            [&] {
                locals.set_symbol_by_name(lvalue, rvalue);
                return type::Typed_RValue{ lvalue, "word", sizeof(void*) };
            },
        m::pattern |
            "+" = [&] { return from_integral_unary_expression(lvalue); },

        m::pattern |
            "-" = [&] { return from_integral_unary_expression(lvalue); },

        m::pattern |
            "++" = [&] { return from_integral_unary_expression(lvalue); },

        m::pattern |
            "--" = [&] { return from_integral_unary_expression(lvalue); },

        m::pattern |
            "~" = [&] { return from_integral_unary_expression(lvalue); },

        m::pattern | m::_ = [&] { return locals.get_symbol_by_name(lvalue); });
}

/**
 * @brief Reassign table entry for a temporary lvalue assignment
 */
void Assignment_Inserter::from_temporary_reassignment(LValue const& lhs,
    LValue const& rhs)
{
    auto& frame = get_stack_frame();
    auto& locals = get_stack_frame().locals;
    auto rvalue = object::lvalue_at_temporary_object_address(rhs, frame);
    if (locals.is_pointer(lhs) and rvalue == "RET") {
        locals.set_symbol_by_name(lhs, "RET");
    }
    if (objects_->is_vector_or_pointer(rvalue, get_stack_frame())) {
        from_pointer_or_vector_assignment(lhs, rvalue);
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

/**
 * @brief Construct table entry for a temporary lvalue assignment
 */
void Assignment_Inserter::from_temporary_assignment(LValue const& lhs,
    LValue const& rhs)
{
    auto& frame = get_stack_frame();
    frame.temporary[lhs] = rhs;
    if (lhs.starts_with("_p"))
        frame.locals.set_symbol_by_name(lhs, rhs);
    // each literal operand of a binary expression is a data section literal
    if (is_single_typed_rvalue(rhs)) {
        objects_->data().insert(type::get_typed_rvalue_from_string(rhs));
    } else if (type::is_binary_expression(rhs)) {
        auto [left, right, _] = type::from_rvalue_binary_expression(rhs);
        for (auto const& operand : { left, right })
            if (is_single_typed_rvalue(operand))
                objects_->data().insert(
                    type::get_typed_rvalue_from_string(operand));
    }
}

/**
 * @brief Assign left-hand-side lvalue to rvalue or rvalue reference
 *
 * A parameter has no storage in the table, so its value is a word
 */
void Assignment_Inserter::from_scaler_symbol_assignment(LValue const& lhs,
    LValue const& rhs)
{
    auto& frame = get_stack_frame();
    auto& locals = frame.locals;
    if (frame.is_parameter(rhs) and not locals.is_defined(rhs)) {
        locals.set_symbol_by_name(lhs, { rhs, "word", sizeof(void*) });
        return;
    }
    locals.set_symbol_by_name(lhs, locals.get_symbol_by_name(rhs));
}

/**
 * @brief
 * Parse numeric ITA unary expressions, where the rvalue may
 * be from the temporary stack or the local frame stack
 */
type::Typed_RValue Assignment_Inserter::from_integral_unary_expression(
    RValue const& lvalue)
{
    auto& frame = get_stack_frame();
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

/**
 * @brief Get the current function's stack frame
 */
object::Function& Assignment_Inserter::get_stack_frame()
{
    return objects_->get_stack_frame(frame_symbol_);
}

} // namespace credence::ir
