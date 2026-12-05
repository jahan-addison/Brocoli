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

#include <credence/error.h>                  // for credence_assert_equal
#include <credence/ir/branch.h>              // for Branch, Last_Branch
#include <credence/ir/instruction.h>         // for Instruction, make_quadruple
#include <credence/ir/temporary/temporary.h> // for ast_to_ita_instructions
#include <credence/language/hir/hir.h> // for data_kind_to_string, get_kind_name
#include <credence/language/lowering.h> // for Lowering
#include <easyjson.h>                   // for JSON
#include <fmt/format.h>                 // for format
#include <matchit.h>                    // for pattern, PatternHelper, match
#include <stack>                        // for stack
#include <string>                       // for basic_string, string
#include <tuple>                        // for get
#include <variant>                      // for get, holds_alternative

namespace credence::ir::statement {

namespace m = matchit;

/**
 * @brief Insert the jump statement at the top of the predicate instruction
 * set, and push the GOTO to resume at the end of the branch instructions
 *
 * Note: a branch nested in another branch ends with a GOTO to the label its
 * parent resumes at, or to the end of its switch
 */
void insert_branch_jump_and_resume_instructions(Context& context,
    Node const& block,
    Instructions& predicate_instructions,
    Instructions& branch_instructions,
    Quadruple const& label,
    detail::Branch::Last_Branch const& tail)
{
    predicate_instructions.emplace_back(make_quadruple(Instruction::IF,
        build_from_branch_comparator_rvalue(
            context, block, predicate_instructions),
        detail::instruction_to_string(Instruction::GOTO),
        std::get<1>(label)));

    if (context.branch.get_branch_depth() > 2) {
        auto jump =
            tail.value_or(context.branch.get_parent_branch(true).value());
        branch_instructions.emplace_back(
            make_quadruple(Instruction::GOTO, std::get<1>(jump)));
    }
}

/**
 * @brief Insert the block instructions of a branch
 */
void insert_branch_block_instructions(Context& context,
    Node const& block,
    Instructions& branch_instructions)
{
    if (block["root"].to_string() == "block") {
        auto block_instructions =
            build_from_block_statement(context, block, false);
        ir::insert(branch_instructions, block_instructions);

    } else {
        auto block_statement = detail::make_block_statement(block);
        insert_branch_block_instructions(
            context, block_statement, branch_instructions);
    }
}

/**
 * @brief Turn an rvalue into a "truthy" comparator for statement
 * predicates
 *
 *  Examples:
 *
 *    if (x > 1)        // _t7 = x > (1:int:4);
 *    if (x)            // _t16 = CMP x;
 *    if (add(x, 1))    // _t23 = CMP RET;
 */
std::string build_from_branch_comparator_rvalue(Context& context,
    Node const& block,
    Instructions& instructions)
{
    std::string temp_lvalue{};
    auto lowered = language::Lowering::lower(
        block, context.internal_symbols, context.symbols);
    auto comparator_instructions = ast_to_ita_instructions(context.symbols,
        block,
        context.internal_symbols,
        &context.temporary,
        &context.identifier)
                                       .first;
    // a parenthesized rvalue is the rvalue it encloses, e.g. `switch ((x))`
    auto const* value = &lowered.value;
    while (std::holds_alternative<language::hir::Data_Kind::Pointer>(*value))
        value = &std::get<language::hir::Data_Kind::Pointer>(*value)->value;
    auto const& rvalue = *value;

    m::match(language::hir::get_kind_name(rvalue))(
        m::pattern | m::or_(std::string{ "relation" },
                         std::string{ "unary" },
                         std::string{ "array" }) =
            [&] {
                ir::insert(instructions, comparator_instructions);
                temp_lvalue =
                    std::get<1>(instructions[instructions.size() - 1]);
            },
        // the value of an assignment is its lvalue, e.g. `switch (C = c)`
        m::pattern | std::string{ "symbol" } =
            [&] {
                ir::insert(instructions, comparator_instructions);
                auto rhs = fmt::format("{} {}",
                    detail::instruction_to_string(Instruction::CMP),
                    std::get<1>(instructions[instructions.size() - 1]));
                auto temp = ir::make_temporary(&context.temporary, rhs);
                instructions.emplace_back(temp);
                temp_lvalue = std::get<1>(temp);
            },
        m::pattern | m::or_(std::string{ "lvalue" }, std::string{ "literal" }) =
            [&] {
                auto rhs = fmt::format("{} {}",
                    detail::instruction_to_string(Instruction::CMP),
                    language::hir::data_kind_to_string(rvalue, false));
                auto temp = ir::make_temporary(&context.temporary, rhs);
                instructions.emplace_back(temp);
                temp_lvalue = std::get<1>(temp);
            },
        m::pattern | std::string{ "function" } =
            [&] {
                ir::insert(instructions, comparator_instructions);
                auto rhs = fmt::format(
                    "{} RET", detail::instruction_to_string(Instruction::CMP));
                auto temp = ir::make_temporary(&context.temporary, rhs);
                instructions.emplace_back(temp);
                temp_lvalue = std::get<1>(temp);
            },
        m::pattern | m::_ =
            [&] {
                ir::insert(instructions, comparator_instructions);
                temp_lvalue =
                    std::get<1>(instructions[instructions.size() - 1]);
            });

    return temp_lvalue;
}

/**
 * @brief Build the instructions of a case statement in a switch
 *
 *  Example:
 *
 *    case 1:
 *      y = 3;
 *      break;
 *
 *  Becomes:
 *
 *    JMP_E _t24 (1:int:4) _L26;
 *    ...
 *  _L26:
 *    y = (3:int:4);
 *    GOTO _L25;
 */
Branch_Instructions build_from_case_statement(Context& context,
    Node const& node,
    std::string const& switch_label,
    detail::Branch::Last_Branch const& tail)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "case");

    auto [predicate_instructions, branch_instructions] =
        make_statement_instructions();
    bool break_statement = false;
    auto jump = context.make_temporary();
    auto statements = node["right"].to_deque();
    auto case_statement = detail::make_block_statement(statements);

    auto condition = language::Lowering::lower(
        node["left"], context.internal_symbols, context.symbols);

    predicate_instructions.emplace_back(make_quadruple(Instruction::JMP_E,
        switch_label,
        language::hir::data_kind_to_string(condition.value, false),
        std::get<1>(jump)));
    if (context.branch.get_branch_depth() > 2) {
        auto resume =
            tail.value_or(context.branch.get_parent_branch(true).value());
        branch_instructions.emplace_back(
            make_quadruple(Instruction::GOTO, std::get<1>(resume)));
    }
    branch_instructions.emplace_back(jump);

    // resolve all blocks in the statement
    if (!statements.empty() and
        statements.back()["root"].to_string() == "break") {
        break_statement = true;
        statements.pop_back();
    }

    insert_branch_block_instructions(
        context, case_statement, branch_instructions);

    if (break_statement)
        if (branch_instructions.empty() or
            !detail::last_instruction_is_jump(branch_instructions.back()))
            branch_instructions.emplace_back(make_quadruple(Instruction::GOTO,
                std::get<1>(context.branch.get_parent_branch().value()),
                ""));

    return { predicate_instructions, branch_instructions };
}

/**
 * @brief Build the instructions of a switch statement
 *
 *  Example:
 *
 *    switch (x) {
 *      case 1:
 *        y = 3;
 *        break;
 *      case 2:
 *        y = 4;
 *        break;
 *    }
 *
 *  Becomes:
 *
 *    _t24 = CMP x;
 *    JMP_E _t24 (1:int:4) _L26;
 *    JMP_E _t24 (2:int:4) _L28;
 *  _L27:
 *  _L25:
 *    ...
 *  _L26:
 *    y = (3:int:4);
 *    GOTO _L25;
 *  _L28:
 *    y = (4:int:4);
 *    GOTO _L27;
 */
Branch_Instructions build_from_switch_statement(Context& context,
    Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "switch");
    auto [predicate_instructions, branch_instructions] =
        make_statement_instructions();
    auto predicate = node["left"];
    auto blocks = node["right"];
    // get the parent label of the switch statement
    auto tail = context.branch.get_parent_branch();
    auto cases = std::stack<detail::Branch::Last_Branch>{};
    auto switch_label = build_from_branch_comparator_rvalue(
        context, predicate, predicate_instructions);
    context.branch.enter_switch(tail);
    for (auto const& statement : blocks.array_range()) {
        auto start = context.make_temporary();
        context.branch.enter_case(start);
        auto [jump_instructions, case_statements] =
            build_from_case_statement(context, statement, switch_label, tail);
        cases.emplace(context.branch.leave_case());
        ir::insert(predicate_instructions, jump_instructions);
        ir::insert(branch_instructions, case_statements);
    }
    while (!cases.empty()) {
        auto label = cases.top();
        predicate_instructions.emplace_back(label.value());
        cases.pop();
    }
    context.branch.leave_switch();
    return { predicate_instructions, branch_instructions };
}

/**
 * @brief Build the instructions of a while statement
 */
Branch_Instructions build_from_while_statement(Context& context,
    Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "while");

    auto [predicate_instructions, branch_instructions] =
        make_statement_instructions();
    auto predicate = node["left"];
    auto blocks = node["right"].to_deque();

    auto tail = context.branch.get_parent_branch(true);
    auto jump = context.make_temporary();
    auto start = context.make_temporary();

    context.branch.resume_at(start);

    predicate_instructions.emplace_back(start);

    insert_branch_jump_and_resume_instructions(context,
        predicate,
        predicate_instructions,
        branch_instructions,
        jump,
        tail);

    branch_instructions.emplace_back(jump);

    insert_branch_block_instructions(
        context, blocks.at(0), branch_instructions);

    return { predicate_instructions, branch_instructions };
}

/**
 * @brief Build the instructions of an if statement
 */
Branch_Instructions build_from_if_statement(Context& context, Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "if");

    auto [predicate_instructions, branch_instructions] =
        make_statement_instructions();

    auto predicate = node["left"];
    auto blocks = node["right"].to_deque();

    auto start = context.make_temporary();
    auto jump = context.make_temporary();

    insert_branch_jump_and_resume_instructions(
        context, predicate, predicate_instructions, branch_instructions, jump);

    branch_instructions.emplace_back(jump);
    context.branch.resume_at(start);

    insert_branch_block_instructions(
        context, blocks.at(0), branch_instructions);

    // no else statement
    if (blocks.at(1).is_null())
        predicate_instructions.emplace_back(start);

    // else statement
    if (!blocks.at(1).is_null()) {
        auto else_label = context.make_temporary();
        if (!detail::last_instruction_is_jump(branch_instructions.back()))
            branch_instructions.emplace_back(make_quadruple(Instruction::GOTO,
                std::get<1>(context.branch.get_parent_branch().value()),
                ""));
        predicate_instructions.emplace_back(
            make_quadruple(Instruction::GOTO, std::get<1>(else_label)));
        branch_instructions.emplace_back(else_label);
        insert_branch_block_instructions(
            context, blocks.at(1), branch_instructions);
        predicate_instructions.emplace_back(start);
    }

    return { predicate_instructions, branch_instructions };
}

} // namespace credence::ir::statement
