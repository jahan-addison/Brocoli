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

#include <algorithm>                      // for transform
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
#include <iterator>                       // for back_inserter
#include <map>                            // for map
#include <matchit.h>                      // for PatternPair, Meet, Ds
#include <memory>                         // for shared_ptr, unique_ptr
#include <stddef.h>                       // for size_t
#include <string>                         // for basic_string, char_traits
#include <string_view>                    // for basic_string_view, stri...
#include <tuple>                          // for get, tuple
#include <utility>                        // for pair, make_pair, cmp_equal
#include <variant>                        // for monostate, variant, visit

namespace credence::ir {

namespace m = matchit;

/**
 * @brief
 * Construct a set of ita instructions from an expression queue.
 */
Instructions queue_to_ita_instructions(
    language::precedence::detail::Shunting_Yard::Container& queue,
    util::AST_Node const& details,
    int* temporary_index,
    bool statement)
{
    using namespace credence::language::type;
    if (queue.empty()) {
        return Instructions{};
    }
    auto context = temporary::Context{ temporary_index };
    for (auto& item : queue) {
        std::visit(
            util::overload{
                [&](Operator op) {
                    switch (op) {
                        // relational operators
                        case Operator::R_EQUAL:
                        case Operator::R_NEQUAL:
                        case Operator::R_LT:
                        case Operator::R_GT:
                        case Operator::R_LE:
                        case Operator::R_GE:
                        case Operator::R_IS:
                        case Operator::R_OR:
                        case Operator::R_AND:
                        // arithmetic binary operators
                        case Operator::B_SUBTRACT:
                        case Operator::B_ADD:
                        case Operator::B_MOD:
                        case Operator::B_MUL:
                        case Operator::B_DIV:
                            temporary::binary_operands_to_temporary_stack(
                                context, op);
                            break;
                        // unary increment/decrement
                        case Operator::PRE_INC:
                        case Operator::POST_INC:
                        case Operator::PRE_DEC:
                        case Operator::POST_DEC:
                            temporary::unary_operand_to_temporary_stack(
                                context, op);
                            break;
                        // bitwise operators
                        case Operator::RSHIFT:
                        case Operator::OR:
                        case Operator::AND:
                        case Operator::LSHIFT:
                        case Operator::XOR:
                            temporary::binary_operands_to_temporary_stack(
                                context, op);
                            break;
                        // unary bitwise and logical operators
                        case Operator::U_NOT:
                        case Operator::U_ONES_COMPLEMENT:
                        // pointer operators
                        case Operator::U_SUBSCRIPT:
                        case Operator::U_INDIRECTION:
                        case Operator::U_ADDR_OF:
                        // unary +/-
                        case Operator::U_MINUS:
                        case Operator::U_PLUS:
                            temporary::unary_operand_to_temporary_stack(
                                context, op);
                            break;
                        // assignment and address operators
                        case Operator::U_CALL:
                            temporary::
                                from_call_operands_to_temporary_instructions(
                                    context, details);
                            break;
                        case Operator::U_PUSH:
                            temporary::
                                from_push_operands_to_temporary_instructions(
                                    context);
                            break;
                        case Operator::B_ASSIGN:
                            temporary::assignment_operands_to_temporary_stack(
                                context);

                            break;
                        case Operator::B_TERNARY:
                            temporary::binary_operands_to_temporary_stack(
                                context, op);
                            context.instructions.emplace_back(make_quadruple(
                                Instruction::POP,
                                std::to_string(
                                    language::literal::TYPE_LITERAL.at("word")
                                        .second),
                                "",
                                ""));
                            break;
                    }
                },
                [&](temporary::Operand const& s) {
                    context.stacks.push_operand(s);
                } },
            item);
    }
    if (!statement)
        temporary::insert_expression_value(context);
    return context.instructions;
}

/**
 * @brief Lower an expression statement into the HIR
 *
 * An expression statement discards its value, so a post-increment or
 * decrement statement is a pre-increment or decrement
 *
 *  Example:
 *
 *    x++;
 *
 *  Becomes:
 *
 *    ++x;
 */
temporary::Operand make_statement_expression(
    language::hir::Data_Kind const& expression)
{
    using language::type::Operator;
    if (std::holds_alternative<language::hir::Data_Kind::Pointer>(
            expression.value)) {
        auto const& kind =
            std::get<language::hir::Data_Kind::Pointer>(expression.value)
                ->value;
        if (std::holds_alternative<language::hir::Data_Kind::Unary>(kind)) {
            auto [op, operand] =
                std::get<language::hir::Data_Kind::Unary>(kind);
            if (op == Operator::POST_INC or op == Operator::POST_DEC) {
                auto pre = op == Operator::POST_INC ? Operator::PRE_INC
                                                    : Operator::PRE_DEC;
                return language::hir::make_kind_pointer(
                    language::hir::Data_Kind::Unary{ pre, operand });
            }
        }
    }
    return language::hir::make_kind_pointer(expression.value);
}

/**
 * @brief Expression node to set of ita instructions
 */
Expression_Instructions ast_to_ita_instructions(Symbol_Table<> const& symbols,
    util::AST_Node const& node,
    util::AST_Node const& details,
    int* temporary_index,
    int* identifier_index,
    bool statement)
{
    auto make_operand = [&](util::AST_Node const& expression) {
        auto lowered = language::Lowering::lower(expression, details, symbols);
        return statement ? make_statement_expression(lowered)
                         : language::hir::make_kind_pointer(lowered.value);
    };
    if (node.JSON_type() == util::AST_Node::Class::Array) {
        temporary::Operands operands{};
        for (auto& expression : node.array_range()) {
            if (expression.JSON_type() == util::AST_Node::Class::Array) {
                auto expressions = expression.array_range();
                std::transform(expressions.begin(),
                    expressions.end(),
                    std::back_inserter(operands),
                    make_operand);
            } else {
                operands.emplace_back(make_operand(expression));
            }
        }
        auto queue = language::precedence::queue_from_expression_operands(
            operands, temporary_index, identifier_index);
        if (queue_dump_stream)
            *queue_dump_stream
                << language::precedence::queue_of_expressions_to_string(queue)
                << '\n';
        auto instructions = queue_to_ita_instructions(
            queue, details, temporary_index, statement);
        return std::make_pair(instructions, queue);

    } else {
        auto type_pointer = language::hir::make_kind_pointer(
            language::Lowering::lower(node, details, symbols).value);
        auto queue = language::precedence::queue_from_expression_operands(
            type_pointer, temporary_index, identifier_index);
        if (queue_dump_stream)
            *queue_dump_stream
                << language::precedence::queue_of_expressions_to_string(queue)
                << '\n';
        auto instructions = queue_to_ita_instructions(
            queue, details, temporary_index, statement);
        return std::make_pair(instructions, queue);
    }
}

} // namespace credence::ir
