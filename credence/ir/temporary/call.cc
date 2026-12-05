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

#include <credence/language/literal.h>   // for TYPE_LITERAL, NULL_LITERAL
#include <credence/language/operators.h> // for Operator, operator_to_s...
#include <credence/util.h>               // for AST_Node, overload
#include <easyjson.h>                    // for JSON
#include <map>                           // for map
#include <matchit.h>                     // for PatternPair, Meet, Ds
#include <string>                        // for basic_string, char_traits
#include <string_view>                   // for basic_string_view, stri...
#include <tuple>                         // for get, tuple
#include <utility>                       // for pair, make_pair, cmp_equal

namespace credence::ir::temporary {

namespace m = matchit;

/**
 * @brief Insert the instructions of a function call, and its return value
 * as a temporary
 *
 *  Example:
 *
 *    y = add(x, 2);
 *
 *  Becomes:
 *
 *    _p2_1 = x;
 *    _p3_2 = (2:int:4);
 *    PUSH _p3_2;
 *    PUSH _p2_1;
 *    CALL add;
 *    POP 16;
 *    _t4 = RET;
 *    y = _t4;
 */
void insert_call_operands(Context& context, util::AST_Node const& details)
{
    auto op = language::type::Operator::U_CALL;
    std::string symbol{};
    if (context.stacks.temporary_count() > 1) {
        auto rhs = context.stacks.top_temporary();
        symbol = rhs;
        context.stacks.pop_temporary();
        auto temp_rhs = ir::make_temporary(context.temporary_index, rhs);
        context.instructions.emplace_back(temp_rhs);
        context.stacks.push_temporary(
            make_unary_temporary_string(op, std::get<1>(temp_rhs)));
        context.instructions.emplace_back(
            make_quadruple(Instruction::CALL, rhs));
        context.stacks.push_temporary(rhs);
    } else {
        if (context.stacks.temporary_count() == 1 and
            context.stacks.operand_count() < 1) {
            auto rhs = context.stacks.top_temporary();
            context.stacks.pop_temporary();
            auto temp_rhs = ir::make_temporary(context.temporary_index, rhs);
            context.instructions.emplace_back(temp_rhs);
            context.stacks.push_temporary(
                make_unary_temporary_string(op, std::get<1>(temp_rhs)));
            symbol = rhs;
            context.instructions.emplace_back(
                make_quadruple(Instruction::CALL, rhs));
            context.stacks.push_temporary(rhs);
        }
        if (context.stacks.operand_count() >= 1) {
            auto operand = context.stacks.top_operand();
            context.stacks.pop_operand();
            auto rhs =
                instruction_temporary_from_expression_operand(context, operand);
            ir::insert(context.instructions, rhs.second);
            symbol = rhs.first;
            context.instructions.emplace_back(
                make_quadruple(Instruction::CALL, rhs.first));
        }
    }
    if (context.parameters_size > 0)
        context.instructions.emplace_back(make_quadruple(Instruction::POP,
            std::to_string(context.parameters_size *
                           language::literal::TYPE_LITERAL.at("word").second),
            "",
            ""));
    // does this function have a return value?
    if (symbol == "getchar" or
        (details.has_key(symbol) and not details[symbol]["void"].is_null() and
            details[symbol]["void"].to_bool() == false)) {
        auto call_return = ir::make_temporary(context.temporary_index, "RET");
        context.instructions.emplace_back(call_return);
        if (context.stacks.operand_count() >= 1) {
            context.stacks.push_temporary(std::get<1>(call_return));
        }
    }
    context.parameters_size = 0;
}

/**
 * @brief Insert a PUSH of the next call argument
 */
void insert_push_operands(Context& context)
{
    if (context.stacks.temporary_count() >= 1) {
        auto rhs = context.stacks.top_temporary();
        context.stacks.pop_temporary();
        context.instructions.emplace_back(
            make_quadruple(Instruction::PUSH, rhs, ""));
    } else {
        if (context.stacks.operand_count() < 1)
            return;
        auto operand = context.stacks.top_operand();
        context.stacks.pop_operand();
        auto rhs =
            instruction_temporary_from_expression_operand(context, operand);
        ir::insert(context.instructions, rhs.second);
        context.instructions.emplace_back(
            make_quadruple(Instruction::PUSH, rhs.first, ""));
    }
    context.parameters_size++;
}

} // namespace credence::ir::temporary
