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
 * Binary operators and temporary stack to instructions
 *
 * Consider the expression `(x > 1 || x < 1)`
 *
 * In order to express this in a set of 3 or 4 expressions, we create the
 * temporaries:
 *
 * clang-format off
 *
 *  _t1 = x > 1
 *  _t2 = x < 1
 *  _t3 = _t1 || _t2
 *
 * clang-format on
 *
 * The binary temporary is "_t3", which we return.
 *
 * We must also keep note of evaluated expressions, i.e wrapped in
 * parenthesis:
 *
 * `(5 + 5) * (6 * 6)`
 *
 * Becomes:
 *
 * clang-format off
 *
 * _t1 = (5:int:4) + (5:int:4);
 * _t2 = (6:int:4) + (6:int:4);
 * _t3 = _t1 * _t2;
 *
 * clang-format on
 *
 * If there is a stack of temporaries from a sub-expression in an operand,
 * we pop them and use the last temporary's identifier for the instruction
 * name of the top of the temporary stack.
 *
 * I.e., the sub-expressions `x > 1` and `x < 1` were popped off the
 * temporary stack, which were assigned _t1 and _t2, and used in _t3
 * for the final binary expression.
 */
void binary_operands_to_temporary_stack(Context& context, Operator op)
{
    auto oss = static_cast<int>(context.stacks.operand_count());
    auto tss = static_cast<int>(context.stacks.temporary_count());
    // two operands above a temporary
    if (oss >= 2 and tss >= 1 and context.stacks.last_two_are_operands()) {
        binary_operands_from_operand_stack(context, op, tss);
        return;
    }
    m::match(oss, tss)(
        // there are at least two items on the temporary
        // stack, pop them as use them as operands
        m::pattern | m::ds(m::_, m::_ >= 2) =
            [&] {
                auto rhs = context.stacks.top_temporary();
                context.stacks.pop_temporary();
                auto lhs = context.stacks.top_temporary();
                context.stacks.pop_temporary();
                auto last_instruction =
                    ir::make_temporary(context.temporary_index,
                        make_binary_temporary_string(
                            insert_temporary_operand(context, lhs),
                            op,
                            insert_temporary_operand(context, rhs)));
                context.instructions.emplace_back(last_instruction);
            },
        // there is exactly one temporary lvalue,
        // and at least one expression operand to use
        m::pattern | m::ds(m::_ >= 1, m::_ == 1) =
            [&] { binary_operands_balanced_temporary_stack(context, op); },
        m::pattern | m::_ =
            [&] {
                m::match(oss)(
                    // if there is only one operand on the stack, the next
                    // result was already evaluated and we take the
                    // temporary lvalues from the last two context.instructions
                    // as operands
                    m::pattern | (oss == 1) =
                        [&] {
                            binary_operands_unbalanced_temporary_stack(
                                context, op);
                        },

                    // empty expression operand stack, do nothing
                    m::pattern | (m::_ < 1) = [&] { return; },

                    // there are two or more operands on
                    // the primary expression stack, use them
                    m::pattern | m::_ =
                        [&] {
                            binary_operands_from_operand_stack(
                                context, op, tss);
                        }

                );
            });
}

/**
 * @brief
 * Pop exactly 1 operand and 1 temporary
 * from each stack into an instruction tuple
 */
void binary_operands_balanced_temporary_stack(Context& context,
    language::type::Operator op)
{
    // the last value pushed is the operator's right-hand-side
    bool temporary_is_rhs = context.stacks.last_is_temporary();
    auto operand1 = context.stacks.top_operand();
    auto rhs = context.stacks.top_temporary();

    if (context.stacks.operand_count() > 1) {
        context.stacks.pop_operand();
    }
    context.stacks.pop_temporary();

    auto lhs = instruction_temporary_from_expression_operand(context, operand1);

    ir::insert(context.instructions, lhs.second);

    auto temp_rhs = ir::make_temporary(context.temporary_index, rhs);

    context.instructions.emplace_back(temp_rhs);

    auto binary = temporary_is_rhs ? make_binary_temporary_string(
                                         lhs.first, op, std::get<1>(temp_rhs))
                                   : make_binary_temporary_string(
                                         std::get<1>(temp_rhs), op, lhs.first);
    context.stacks.push_temporary(binary);
    // an lvalue at the end of a call stack
    if (operand1->index() == 6 and context.stacks.operand_count() == 0) {
        auto temp_lhs = ir::make_temporary(context.temporary_index, binary);
        context.instructions.emplace_back(temp_lhs);
    }
}

/**
 * @brief
 * There is only one operand on the stack, and no temporaries,
 * so use the lvalue from the last instruction for the LHS.
 */
void binary_operands_unbalanced_temporary_stack(Context& context,
    language::type::Operator op)
{
    auto rhs_lvalue = language::hir::data_kind_to_string(
        *context.stacks.top_operand(), false);
    auto operand = context.stacks.top_operand();

    if (context.instructions.empty())
        return;

    auto last = context.instructions[context.instructions.size() - 1];

    m::match(static_cast<int>(context.instructions.size()))(
        m::pattern | (m::_ > 1) =
            [&] {
                size_t last_index = 2;
                Quadruple last_lvalue =
                    context
                        .instructions[context.instructions.size() - last_index];
                // backtrack the instruction stack and grab the last lvalue
                while (std::get<0>(last_lvalue) != Instruction::MOV and
                       last_index < context.instructions.size()) {
                    last_lvalue =
                        context.instructions[context.instructions.size() -
                                             last_index];
                    last_index++;
                }
                auto operand_temp = ir::make_temporary(context.temporary_index,
                    make_binary_temporary_string(
                        std::get<1>(last_lvalue), op, std::get<1>(last)));
                context.instructions.emplace_back(operand_temp);
                context.stacks.push_temporary(std::get<1>(operand_temp));
            },
        m::pattern | 1 =
            [&] {
                auto operand_temp = ir::make_temporary(context.temporary_index,
                    make_binary_temporary_string(
                        rhs_lvalue, op, std::get<1>(last)));
                context.instructions.emplace_back(operand_temp);
                context.stacks.push_temporary(std::get<1>(operand_temp));
            }

    );
}

/**
 * @brief Pop two operands from the operand stack into an instruction tuple
 */
void binary_operands_from_operand_stack(Context& context,
    language::type::Operator op,
    int temporaries)
{
    auto operand1 = context.stacks.top_operand();
    context.stacks.pop_operand();
    auto operand2 = context.stacks.top_operand();
    context.stacks.pop_operand();
    auto rhs_name = insert_and_create_temporary_from_operand(context, operand1);
    auto lhs_name = insert_and_create_temporary_from_operand(context, operand2);

    // with a temporary below the operands, the result is a new temporary
    if (temporaries > 0) {
        auto operand_temp = ir::make_temporary(context.temporary_index,
            make_binary_temporary_string(lhs_name.first, op, rhs_name.first));
        context.instructions.emplace_back(operand_temp);
        context.stacks.push_temporary(std::get<1>(operand_temp));
        return;
    }

    if (lhs_name.second == 0 and rhs_name.second == 0 and temporaries == 0) {
        // if the lhs is an lvalue, use the temporary from the last
        // instruction
        auto operand_temp = ir::make_temporary(context.temporary_index,
            make_binary_temporary_string(lhs_name.first, op, rhs_name.first));
        language::hir::Data_Kind::LValue temp_lvalue = std::make_pair(
            std::get<1>(operand_temp), language::literal::NULL_LITERAL);
        context.stacks.push_operand(
            language::hir::make_kind_pointer(temp_lvalue));
        context.instructions.emplace_back(operand_temp);
    } else {
        context.stacks.push_temporary(
            make_binary_temporary_string(lhs_name.first, op, rhs_name.first));
    }
}

/**
 * @brief Operand of a binary temporary, where an expression on the temporary
 * stack is assigned a temporary first
 *
 *  Example:
 *
 *    _t3 || _t5
 *
 *  Becomes:
 *
 *    _t6 = _t3 || _t5;
 */
std::string insert_temporary_operand(Context& context,
    std::string const& operand)
{
    if (!util::contains(operand, " "))
        return operand;
    auto temporary = ir::make_temporary(context.temporary_index, operand);
    context.instructions.emplace_back(temporary);
    return std::get<1>(temporary);
}

} // namespace credence::ir::temporary
