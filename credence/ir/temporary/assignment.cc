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

#include <credence/language/hir/hir.h> // for Data_Kind, data_kind_to_string
#include <matchit.h>                   // for PatternPair, Meet, Ds
#include <string>                      // for basic_string, char_traits
#include <tuple>                       // for get, tuple

namespace credence::ir::temporary {

namespace m = matchit;

/**
 * @brief Construct temporary lvalues from assignment operator
 */
void assignment_operands_to_temporary_stack(Context& context)
{
    auto oss = static_cast<int>(context.stacks.operand_count());
    auto tss = static_cast<int>(context.stacks.temporary_count());
    m::match(oss, tss)(
        m::pattern | m::ds(m::_ >= 1, m::_ >= 1) =
            [&] {
                auto rhs = context.stacks.top_temporary();
                context.stacks.pop_temporary();
                auto lvalue = context.stacks.top_operand();
                context.stacks.pop_operand();
                auto lhs = instruction_temporary_from_expression_operand(
                    context, lvalue);
                ir::insert(context.instructions, lhs.second);
                context.instructions.emplace_back(
                    make_quadruple(Instruction::MOV, lhs.first, rhs));
            },
        m::pattern | ds(m::_ == 1, m::_ == 0) =
            [&] {
                auto lhs_expression = language::hir::data_kind_to_string(
                    *context.stacks.top_operand(), false);
                context.stacks.pop_operand();
                if (context.instructions.size() > 1) {
                    auto last =
                        context.instructions[context.instructions.size() - 1];
                    context.instructions.emplace_back(make_quadruple(
                        Instruction::MOV, lhs_expression, std::get<1>(last)));
                }
            },
        m::pattern | m::ds(m::_ >= 2, m::_ == 0) =
            [&] {
                auto operand1 = context.stacks.top_operand();
                context.stacks.pop_operand();
                auto operand2 = context.stacks.top_operand();
                context.stacks.pop_operand();

                auto lhs = instruction_temporary_from_expression_operand(
                    context, operand2);
                auto rhs = instruction_temporary_from_expression_operand(
                    context, operand1);
                ir::insert(context.instructions, lhs.second);
                ir::insert(context.instructions, rhs.second);
                context.instructions.emplace_back(
                    make_quadruple(Instruction::MOV, lhs.first, rhs.first));
            });
}

} // namespace credence::ir::temporary
