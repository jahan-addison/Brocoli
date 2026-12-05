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

#include <credence/ir/temporary/temporary.h>

#include <credence/ir/ita.h>              // for make_temporary, Instruc...
#include <credence/language/hir/hir.h>    // for Data_Kind, data_kind_to_string
#include <credence/language/literal.h>    // for TYPE_LITERAL, NULL_LITERAL
#include <credence/language/lowering.h>   // for Lowering
#include <credence/language/operators.h>  // for Operator, operator_to_s...
#include <credence/language/precedence.h> // for queue_from_expression_o...
#include <credence/symbol.h>              // for Symbol_Table
#include <credence/types.h>               // for is_temporary
#include <credence/util.h>                // for AST_Node, overload
#include <deque>                          // for deque
#include <easyjson.h>                     // for JSON
#include <fmt/base.h>                     // for copy
#include <fmt/compile.h>                  // for format
#include <map>                            // for map
#include <matchit.h>                      // for PatternPair, Meet, Ds
#include <memory>                         // for shared_ptr, unique_ptr
#include <stddef.h>                       // for size_t
#include <string>                         // for basic_string, char_traits
#include <string_view>                    // for basic_string_view, stri...
#include <tuple>                          // for get, tuple
#include <utility>                        // for pair, make_pair, cmp_equal
#include <variant>                        // for monostate, variant, visit

namespace credence::ir::temporary {

namespace m = matchit;

/**
 * @brief
 * Construct a temporary lvalue from a recursive expression
 *  See Data_Kind in `hir.h' for details.
 */
Temporary_Instructions instruction_temporary_from_expression_operand(
    Context& context,
    Operand& operand)
{
    Instructions instructions{};
    std::string temp_name{};
    std::visit(
        util::overload{ [&](std::monostate) {},
            [&](language::hir::Data_Kind::Pointer const& s) {
                auto unwrap_type = language::hir::make_kind_pointer(s->value);
                auto pointer = instruction_temporary_from_expression_operand(
                    context, unwrap_type);
                ir::insert(instructions, pointer.second);
                temp_name = pointer.first;
            },
            [&](language::literal::Array&) {},
            [&](language::literal::Literal&) {
                temp_name = language::hir::data_kind_to_string(*operand, false);
            },
            [&](language::hir::Data_Kind::LValue&) {
                temp_name = language::hir::data_kind_to_string(*operand, false);
            },
            [&](language::hir::Data_Kind::Unary& s) {
                auto op = s.first;
                auto rhs_expression = s.second;
                auto unwrap_rhs_type =
                    language::hir::make_kind_pointer(s.second->value);
                auto rhs = instruction_temporary_from_expression_operand(
                    context, unwrap_rhs_type);
                ir::insert(instructions, rhs.second);
                auto temp =
                    ir::make_temporary(context.temporary_index, rhs.first);

                auto unary = ir::make_temporary(context.temporary_index,
                    make_unary_temporary_string(op, std::get<1>(temp)));
                instructions.emplace_back(unary);
                temp_name = std::get<1>(unary);
            },
            [&](language::hir::Data_Kind::Relation& s) {
                auto op = s.first;
                if (s.second.size() == 2) {
                    auto unwrap_lhs_type =
                        language::hir::make_kind_pointer(s.second.at(0)->value);
                    auto unwrap_rhs_type =
                        language::hir::make_kind_pointer(s.second.at(1)->value);
                    auto lhs = instruction_temporary_from_expression_operand(
                        context, unwrap_lhs_type);
                    auto rhs = instruction_temporary_from_expression_operand(
                        context, unwrap_rhs_type);
                    auto relation = ir::make_temporary(context.temporary_index,
                        make_binary_temporary_string(lhs.first, op, rhs.first));
                    instructions.emplace_back(relation);
                    temp_name = std::get<1>(relation);
                }
            },
            [&](language::hir::Data_Kind::Function const& s) {
                temp_name = language::hir::data_kind_to_string(s.first, false);
            },
            [&](language::hir::Data_Kind::Symbol const& s) {
                temp_name = language::hir::data_kind_to_string(s.first, false);
            } },
        *operand);

    return std::make_pair(temp_name, instructions);
}

/**
 * @brief Create and insert instructions from an expression operand
 *  See Data_Kind in `hir.h' for details.
 */
language::literal::Size insert_and_create_temporary_from_operand(
    Context& context,
    Operand& operand)
{
    auto inst_temp =
        instruction_temporary_from_expression_operand(context, operand);
    if (inst_temp.second.size() > 0) {
        ir::insert(context.instructions, inst_temp.second);
        return std::make_pair(inst_temp.first, inst_temp.second.size());
    } else {
        return std::make_pair(
            language::hir::data_kind_to_string(*operand, false), 0);
    }
}

/**
 * @brief Insert an expression's value as the last instruction
 *
 * An expression's value is the top of the temporary stack, not always the last
 * instruction's left-hand-side
 *
 *  Example:
 *
 *    return(-x - 1);
 *
 *    _t1 = - x;
 *    _t2 = _t1;
 *
 *  Becomes:
 *
 *    _t1 = - x;
 *    _t2 = _t1;
 *    _t3 = _t2 - (1:int:4);
 */
void insert_expression_value(Context& context)
{
    if ((context.stacks.temporary_count() == 0))
        return;
    auto value = context.stacks.top_temporary();
    if (!context.instructions.empty() and
        std::get<1>(context.instructions.back()) == value)
        return;
    context.instructions.emplace_back(
        ir::make_temporary(context.temporary_index, value));
}

} // namespace credence::ir::temporary
