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

#include <credence/ir/statement/statement.h>

#include <credence/error.h>          // for credence_assert_equal
#include <credence/ir/branch.h>      // for Branch
#include <credence/ir/instruction.h> // for Instruction, make_quadruple, insert
#include <easyjson.h>                // for JSON
#include <matchit.h>                 // for pattern, PatternHelper, match
#include <string_view>               // for string_view
#include <tuple>                     // for get

namespace credence::ir::statement {

namespace m = matchit;

/**
 * @brief Setup branch state and label stack based on statement type
 */
void build_statement_setup_branches(Context& context,
    std::string_view type,
    Instructions& instructions)
{
    if (context.branch.is_branching_statement(type)) {
        context.branch.increment_branch_level();
        instructions.emplace_back(context.branch.get_branch().value());
    }
}

/**
 * @brief Teardown branch state and jump to resume from label on stack
 */
void build_statement_teardown_branches(Context& context,
    std::string_view type,
    Instructions& instructions)
{
    if (context.branch.is_branching_statement(type)) {
        bool lookbehind = type == "while";
        if (instructions.empty() or
            not context.branch.last_instruction_is_jump(instructions.back()))
            instructions.emplace_back(make_quadruple(Instruction::GOTO,
                std::get<1>(
                    context.branch.get_parent_branch(lookbehind).value()),
                ""));
        context.branch.pop_branch();
        context.branch.decrement_branch_level(true);
    }
}

/**
 * @brief Construct a set of ita instructions from a block statement
 */
Instructions build_from_block_statement(Context& context,
    Node const& node,
    bool root_function_scope)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "block");

    auto [instructions, branches] = make_statement_instructions();
    auto statements = node["left"];

    for (auto& statement : statements.array_range()) {
        auto statement_type = statement["root"].to_string();

        build_statement_setup_branches(context, statement_type, instructions);

        m::match(statement_type)(
            m::pattern | "auto" =
                [&] {
                    build_from_auto_statement(context, statement, instructions);
                },
            m::pattern | "extrn" =
                [&] {
                    build_from_extrn_statement(
                        context, statement, instructions);
                },
            m::pattern | "union" =
                [&] {
                    build_from_union_statement(
                        context, statement, instructions);
                },
            m::pattern | "if" =
                [&] {
                    auto [jump_instructions, if_instructions] =
                        build_from_if_statement(context, statement);
                    ir::insert(instructions, jump_instructions);
                    ir::insert(branches, if_instructions);
                },
            m::pattern | "switch" =
                [&] {
                    auto [jump_instructions, switch_statements] =
                        build_from_switch_statement(context, statement);
                    ir::insert(instructions, jump_instructions);
                    ir::insert(branches, switch_statements);
                },
            m::pattern | "while" =
                [&] {
                    auto [jump_instructions, while_instructions] =
                        build_from_while_statement(context, statement);
                    ir::insert(instructions, jump_instructions);
                    ir::insert(branches, while_instructions);
                },
            m::pattern | "rvalue" =
                [&] {
                    auto rvalue_instructions =
                        build_from_rvalue_statement(context, statement);
                    ir::insert(instructions, rvalue_instructions);
                },
            m::pattern | "label" =
                [&] {
                    auto label_instructions =
                        build_from_label_statement(statement);
                    ir::insert(instructions, label_instructions);
                },
            m::pattern | "goto" =
                [&] {
                    auto goto_instructions =
                        build_from_goto_statement(context, statement);
                    ir::insert(instructions, goto_instructions);
                },
            m::pattern | "return" =
                [&] {
                    auto return_instructions =
                        build_from_return_statement(context, statement);
                    ir::insert(instructions, return_instructions);
                }

        );

        build_statement_teardown_branches(context, statement_type, branches);
    }

    if (root_function_scope) {
        context.branch.teardown();
        // the last return of the function body falls through to its end
        if (instructions.size() > 1 and
            std::get<Instruction>(instructions.back()) == Instruction::GOTO and
            std::get<Instruction>(instructions[instructions.size() - 2]) ==
                Instruction::RETURN)
            instructions.pop_back();
        instructions.emplace_back(context.branch.get_root_branch().value());
        instructions.emplace_back(make_quadruple(Instruction::LEAVE));
    }

    ir::insert(instructions, branches);
    return instructions;
}

} // namespace credence::ir::statement
