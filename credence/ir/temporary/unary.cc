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
 * Unary operators and temporary stack to instructions
 *
 * clang-format off
 *
 *  _t1 = glt(6) || glt(2)
 *  _t2 = ~ 5
 *  _t3 = _t1 || _t2
 *    x = _t3
 *
 * clang-format on
 *
 * The final temporary is "_t3", which we set to our x operand.
 *
 * If there is a stack of temporaries from a previous operand, we pop them
 * and use the newest temporary's identifier for the instruction name of
 * the top of the temporary stack.
 *
 * I.e., the sub expression "~ 5" was pushed on to a temporary stack, with
 * identifier _t2. We popped it off and used it in our final temporary.
 */
void unary_operand_to_temporary_stack(Context& context,
    language::type::Operator op)
{
    auto oss = static_cast<int>(context.stacks.operand_count());
    auto tss = static_cast<int>(context.stacks.temporary_count());
    m::match(oss, tss)(
        // the primary operand stack is empty, do nothing
        m::pattern | m::ds(m::_ == 0, m::_) = [&] { return; },
        //  the temporary stack is empty, create our first temp lvalue
        m::pattern | m::ds(m::_, m::_ > 1) =
            [&] {
                auto operand1 = context.stacks.top_temporary();
                context.stacks.pop_temporary();
                auto unary = ir::make_temporary(context.temporary_index,
                    make_unary_temporary_string(op, operand1));
                context.stacks.push_temporary(
                    make_unary_temporary_string(op, std::get<1>(unary)));
            },
        m::pattern | m::_ =
            [&] {
                auto operand1 = context.stacks.top_operand();
                context.stacks.pop_operand();
                if (context.stacks.temporary_count() == 1) {
                    // if the temporary stack has a single
                    // lvalue, pop it to a new temporary first
                    auto last_temporary = context.stacks.top_temporary();
                    if (!type::is_temporary(
                            last_temporary)) { // prevent _tx = _tx assignments
                        context.stacks.pop_temporary();
                        auto last_expression = ir::make_temporary(
                            context.temporary_index, last_temporary);
                        context.instructions.emplace_back(last_expression);
                        context.stacks.push_temporary(
                            std::get<1>(last_expression));
                    }
                }
                auto rhs = instruction_temporary_from_expression_operand(
                    context, operand1);
                ir::insert(context.instructions, rhs.second);
                m::match(std::cmp_equal(tss, 0))(
                    m::pattern | true =
                        [&] {
                            // If the operand is an lvalue, use it,
                            // otherwise create a temporary and assign it
                            // the unary expression
                            if (language::hir::is_kind(operand1, "lvalue") and
                                is_in_place_unary_operator(op)) {
                                auto lvalue =
                                    language::hir::data_kind_to_string(
                                        *operand1, false);
                                auto unary = make_quadruple(Instruction::MOV,
                                    lvalue,
                                    language::type::operator_to_string(op),
                                    rhs.first);
                                if (is_post_unary_operator(op)) {
                                    // a post-increment's value is its operand
                                    // before the increment
                                    auto value = ir::make_temporary(
                                        context.temporary_index, lvalue);
                                    context.instructions.emplace_back(value);
                                    context.instructions.emplace_back(unary);
                                    context.stacks.push_temporary(
                                        std::get<1>(value));
                                } else {
                                    context.instructions.emplace_back(unary);
                                    context.stacks.push_operand(operand1);
                                }
                            } else {
                                auto operand_temp = ir::make_temporary(
                                    context.temporary_index,
                                    make_unary_temporary_string(op, rhs.first));
                                context.instructions.emplace_back(operand_temp);
                                context.stacks.push_temporary(
                                    std::get<1>(operand_temp));
                            }
                        },
                    m::pattern | m::_ =
                        [&] {
                            // pop the last expression as the unary operand
                            auto unary =
                                ir::make_temporary(context.temporary_index,
                                    make_unary_temporary_string(op, rhs.first));
                            context.instructions.emplace_back(unary);
                            context.stacks.push_temporary(std::get<1>(unary));
                        }

                );
            });
}

} // namespace credence::ir::temporary
