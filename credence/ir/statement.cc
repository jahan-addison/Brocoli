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

#include <credence/ir/statement.h>

#include <credence/error.h>            // for assert_equal_impl, credence_...
#include <credence/ir/temporary.h>     // for ast_to_ita_instructions
#include <credence/language/hir/hir.h> // for data_kind_to_string, get_kind_name
#include <credence/language/literal.h> // for WORD_LITERAL, NULL_LITERAL
#include <credence/language/lowering.h> // for Lowering
#include <credence/symbol.h>            // for Symbol_Table
#include <credence/types.h>             // for get_unary_operator, is_unary...
#include <credence/util.h>              // for range_contains, AST_Node
#include <easyjson.h>                   // for JSON
#include <fmt/format.h>                 // for format
#include <initializer_list>             // for initializer_list
#include <matchit.h>                    // for pattern, PatternHelper, Patt...
#include <memory>                       // for shared_ptr
#include <utility>                      // for get, pair, cmp_not_equal
#include <variant>                      // for monostate, get, variant

namespace credence::ir {

namespace m = matchit;

/**
 * @brief Setup branch state and label stack based on statement type
 */
void Statement_Builder::build_statement_setup_branches(std::string_view type,
    Instructions& instructions)
{
    if (context_.branch.is_branching_statement(type)) {
        context_.branch.increment_branch_level();
        instructions.emplace_back(context_.branch.stack.top().value());
    }
}

/**
 * @brief Teardown branch state and jump to resume from label on stack
 */
void Statement_Builder::build_statement_teardown_branches(std::string_view type,
    Instructions& instructions)
{
    if (context_.branch.is_branching_statement(type)) {
        bool lookbehind = type == "while";
        if (instructions.empty() or
            not context_.branch.last_instruction_is_jump(instructions.back()))
            instructions.emplace_back(make_quadruple(Instruction::GOTO,
                std::get<1>(
                    context_.branch.get_parent_branch(lookbehind).value()),
                ""));
        context_.branch.stack.pop();
        context_.branch.decrement_branch_level(true);
    }
}

/**
 *
 * @brief Construct a set of ita instructions from a block statement
 */
Instructions Statement_Builder::build_from_block_statement(Node const& node,
    bool root_function_scope)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "block");

    auto [instructions, branches] = make_statement_instructions();
    auto statements = node["left"];

    for (auto& statement : statements.array_range()) {
        auto statement_type = statement["root"].to_string();

        build_statement_setup_branches(statement_type, instructions);

        m::match(statement_type)(
            m::pattern | "auto" =
                [&] { build_from_auto_statement(statement, instructions); },
            m::pattern | "extrn" =
                [&] { build_from_extrn_statement(statement, instructions); },
            m::pattern | "union" =
                [&] { build_from_union_statement(statement, instructions); },
            m::pattern | "if" =
                [&] {
                    auto [jump_instructions, if_instructions] =
                        build_from_if_statement(statement);
                    ir::insert(instructions, jump_instructions);
                    ir::insert(branches, if_instructions);
                },
            m::pattern | "switch" =
                [&] {
                    auto [jump_instructions, switch_statements] =
                        build_from_switch_statement(statement);
                    ir::insert(instructions, jump_instructions);
                    ir::insert(branches, switch_statements);
                },
            m::pattern | "while" =
                [&] {
                    auto [jump_instructions, while_instructions] =
                        build_from_while_statement(statement);
                    ir::insert(instructions, jump_instructions);
                    ir::insert(branches, while_instructions);
                },
            m::pattern | "rvalue" =
                [&] {
                    auto rvalue_instructions =
                        build_from_rvalue_statement(statement);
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
                        build_from_goto_statement(statement);
                    ir::insert(instructions, goto_instructions);
                },
            m::pattern | "return" =
                [&] {
                    auto return_instructions =
                        build_from_return_statement(statement);
                    ir::insert(instructions, return_instructions);
                }

        );

        build_statement_teardown_branches(statement_type, branches);
    }

    if (root_function_scope) {
        context_.branch.teardown();
        // the last return of the function body falls through to its end
        if (instructions.size() > 1 and
            std::get<Instruction>(instructions.back()) == Instruction::GOTO and
            std::get<Instruction>(instructions[instructions.size() - 2]) ==
                Instruction::RETURN)
            instructions.pop_back();
        instructions.emplace_back(context_.branch.get_root_branch().value());
        instructions.emplace_back(make_quadruple(Instruction::LEAVE));
    }

    ir::insert(instructions, branches);
    return instructions;
}

/**
 * @brief Insert the jump statement at the top of the predicate instruction
 * set, and push the GOTO to resume at the end of the branch instructions
 *
 * Note that generally the build_from_block_statement add
 * the GOTO, we add it here during stacks of branches
 */
void Statement_Builder::insert_branch_jump_and_resume_instructions(
    Node const& block,
    Instructions& predicate_instructions,
    Instructions& branch_instructions,
    Quadruple const& label,
    detail::Branch::Last_Branch const& tail)
{
    predicate_instructions.emplace_back(make_quadruple(Instruction::IF,
        build_from_branch_comparator_rvalue(block, predicate_instructions),
        detail::instruction_to_string(Instruction::GOTO),
        std::get<1>(label)));

    if (context_.branch.stack.size() > 2) {
        auto jump =
            tail.value_or(context_.branch.get_parent_branch(true).value());
        branch_instructions.emplace_back(
            make_quadruple(Instruction::GOTO, std::get<1>(jump)));
    }
}

/**
 * @brief Construct block statement ita instructions for a branch
 */
void Statement_Builder::insert_branch_block_instructions(Node const& block,
    Instructions& branch_instructions)
{
    if (block["root"].to_string() == "block") {
        auto block_instructions = build_from_block_statement(block, false);
        ir::insert(branch_instructions, block_instructions);

    } else {
        auto block_statement = detail::make_block_statement(block);
        insert_branch_block_instructions(block_statement, branch_instructions);
    }
}

/**
 * @brief Turn an rvalue into a "truthy" comparator for statement
 * predicates
 */
std::string Statement_Builder::build_from_branch_comparator_rvalue(
    Node const& block,
    Instructions& instructions)
{
    std::string temp_lvalue{};
    auto lowered = language::Lowering::lower(
        block, context_.internal_symbols_, context_.symbols_);
    auto comparator_instructions = ast_to_ita_instructions(context_.symbols_,
        block,
        context_.internal_symbols_,
        &context_.temporary,
        &context_.identifier)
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
                auto temp = ir::make_temporary(&context_.temporary, rhs);
                instructions.emplace_back(temp);
                temp_lvalue = std::get<1>(temp);
            },
        m::pattern | m::or_(std::string{ "lvalue" }, std::string{ "literal" }) =
            [&] {
                auto rhs = fmt::format("{} {}",
                    detail::instruction_to_string(Instruction::CMP),
                    language::hir::data_kind_to_string(rvalue, false));
                auto temp = ir::make_temporary(&context_.temporary, rhs);
                instructions.emplace_back(temp);
                temp_lvalue = std::get<1>(temp);
            },
        m::pattern | std::string{ "function" } =
            [&] {
                ir::insert(instructions, comparator_instructions);
                auto rhs = fmt::format(
                    "{} RET", detail::instruction_to_string(Instruction::CMP));
                auto temp = ir::make_temporary(&context_.temporary, rhs);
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
 * @brief Construct ita instructions from a case statement in a switch
 */
Statement_Builder::Branch_Instructions
Statement_Builder::build_from_case_statement(Node const& node,
    std::string const& switch_label,
    detail::Branch::Last_Branch const& tail)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "case");

    auto [predicate_instructions, branch_instructions] =
        make_statement_instructions();
    bool break_statement = false;
    auto jump = context_.make_temporary();
    auto statements = node["right"].to_deque();
    auto case_statement = detail::make_block_statement(statements);

    auto condition = language::Lowering::lower(
        node["left"], context_.internal_symbols_, context_.symbols_);

    predicate_instructions.emplace_back(make_quadruple(Instruction::JMP_E,
        switch_label,
        language::hir::data_kind_to_string(condition.value, false),
        std::get<1>(jump)));
    if (context_.branch.stack.size() > 2) {
        auto jump =
            tail.value_or(context_.branch.get_parent_branch(true).value());
        branch_instructions.emplace_back(
            make_quadruple(Instruction::GOTO, std::get<1>(jump)));
    }
    branch_instructions.emplace_back(jump);

    // resolve all blocks in the statement
    if (!statements.empty() and
        statements.back()["root"].to_string() == "break") {
        break_statement = true;
        statements.pop_back();
    }

    insert_branch_block_instructions(case_statement, branch_instructions);

    if (break_statement)
        if (branch_instructions.empty() or
            !context_.branch.last_instruction_is_jump(
                branch_instructions.back()))
            branch_instructions.emplace_back(make_quadruple(Instruction::GOTO,
                std::get<1>(context_.branch.get_parent_branch().value()),
                ""));

    return { predicate_instructions, branch_instructions };
}

/**
 * @brief Construct ita instructions from a switch statement
 */
Statement_Builder::Branch_Instructions
Statement_Builder::build_from_switch_statement(Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "switch");
    auto [predicate_instructions, branch_instructions] =
        make_statement_instructions();
    auto predicate = node["left"];
    auto blocks = node["right"];
    // get the parent label of the switch statement
    auto tail = context_.branch.get_parent_branch();
    auto cases = std::stack<detail::Branch::Last_Branch>{};
    auto switch_label =
        build_from_branch_comparator_rvalue(predicate, predicate_instructions);
    context_.branch.stack.emplace(tail);
    for (auto& statement : blocks.array_range()) {
        auto start = context_.make_temporary();
        context_.branch.stack.emplace(start);
        auto [jump_instructions, case_statements] =
            build_from_case_statement(statement, switch_label, tail);
        cases.emplace(context_.branch.stack.top());
        ir::insert(predicate_instructions, jump_instructions);
        ir::insert(branch_instructions, case_statements);
        context_.branch.stack.pop();
    }
    while (!cases.empty()) {
        auto label = cases.top();
        predicate_instructions.emplace_back(label.value());
        cases.pop();
    }
    context_.branch.stack.pop();
    return { predicate_instructions, branch_instructions };
}

/**
 * @brief Construct ita instructions from a while statement
 */
Statement_Builder::Branch_Instructions
Statement_Builder::build_from_while_statement(Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "while");

    auto [predicate_instructions, branch_instructions] =
        make_statement_instructions();
    auto predicate = node["left"];
    auto blocks = node["right"].to_deque();

    auto tail = context_.branch.get_parent_branch(true);
    auto jump = context_.make_temporary();
    auto start = context_.make_temporary();

    context_.branch.stack.emplace(start);

    predicate_instructions.emplace_back(start);

    insert_branch_jump_and_resume_instructions(
        predicate, predicate_instructions, branch_instructions, jump, tail);

    branch_instructions.emplace_back(jump);

    insert_branch_block_instructions(blocks.at(0), branch_instructions);

    return { predicate_instructions, branch_instructions };
}

/**
 * @brief Construct ita instructions from an if statement
 */
Statement_Builder::Branch_Instructions
Statement_Builder::build_from_if_statement(Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "if");

    auto [predicate_instructions, branch_instructions] =
        make_statement_instructions();

    auto predicate = node["left"];
    auto blocks = node["right"].to_deque();

    auto start = context_.make_temporary();
    auto jump = context_.make_temporary();

    insert_branch_jump_and_resume_instructions(
        predicate, predicate_instructions, branch_instructions, jump);

    branch_instructions.emplace_back(jump);
    context_.branch.stack.emplace(start);

    insert_branch_block_instructions(blocks.at(0), branch_instructions);

    // no else statement
    if (blocks.at(1).is_null())
        predicate_instructions.emplace_back(start);

    // else statement
    if (!blocks.at(1).is_null()) {
        auto else_label = context_.make_temporary();
        if (!context_.branch.last_instruction_is_jump(
                branch_instructions.back()))
            branch_instructions.emplace_back(make_quadruple(Instruction::GOTO,
                std::get<1>(context_.branch.get_parent_branch().value()),
                ""));
        predicate_instructions.emplace_back(
            make_quadruple(Instruction::GOTO, std::get<1>(else_label)));
        branch_instructions.emplace_back(else_label);
        insert_branch_block_instructions(blocks.at(1), branch_instructions);
        predicate_instructions.emplace_back(start);
    }

    return { predicate_instructions, branch_instructions };
}

/**
 * @brief Construct ita instructions from a label statement
 */
Instructions Statement_Builder::build_from_label_statement(Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "label");
    credence_assert(node.has_key("left"));
    Instructions instructions{};
    auto statement = node["left"];
    auto label = statement.to_deque().front().to_string();
    instructions.emplace_back(
        make_quadruple(Instruction::LABEL, fmt::format("__L{}", label), ""));
    return instructions;
}

/**
 * @brief Construct a set of ita instructions from a goto statement
 */
Instructions Statement_Builder::build_from_goto_statement(Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "goto");
    credence_assert(node.has_key("left"));
    Instructions instructions{};
    language::Lowering lowering{ context_.internal_symbols_,
        context_.symbols_ };
    auto statement = node["left"];
    auto label = statement.to_deque().front().to_string();
    if (!lowering.is_defined(label))
        credence_error(
            fmt::format("Error: label \"{}\" does not exist", label));

    instructions.emplace_back(
        make_quadruple(Instruction::GOTO, fmt::format("__L{}", label), ""));
    return instructions;
}

/**
 * @brief Construct a set of ita instructions from a block statement
 */
Instructions Statement_Builder::build_from_return_statement(Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "return");
    credence_assert(node.has_key("left"));
    Instructions instructions{};
    auto return_statement = node["left"];
    auto return_instructions = ast_to_ita_instructions(context_.symbols_,
        return_statement,
        context_.internal_symbols_,
        &context_.temporary,
        &context_.identifier);
    ir::insert(instructions, return_instructions.first);
    // a call's return value, e.g. `return(f(x));`
    if (!instructions.empty() and
        (std::get<Instruction>(instructions.back()) == Instruction::POP or
            std::get<Instruction>(instructions.back()) == Instruction::CALL))
        instructions.emplace_back(
            ir::make_temporary(&context_.temporary, "RET"));
    if (!return_instructions.second.empty() and instructions.empty()) {
        auto last_rvalue = std::get<language::hir::Data_Kind::Kind_Pointer>(
            return_instructions.second.back());
        instructions.emplace_back(make_quadruple(Instruction::RETURN,
            language::hir::data_kind_to_string(*last_rvalue),
            ""));
    } else {
        auto last = instructions[instructions.size() - 1];
        instructions.emplace_back(
            make_quadruple(Instruction::RETURN, std::get<1>(last)));
    }
    // resume at the end of the function, see build_from_block_statement
    if (context_.branch.get_root_branch().has_value())
        instructions.emplace_back(make_quadruple(Instruction::GOTO,
            std::get<1>(context_.branch.get_root_branch().value()),
            ""));
    return instructions;
}

/**
 * @brief Symbol construction from extrn declaration statements
 */
void Statement_Builder::build_from_extrn_statement(Node const& node,
    Instructions& instructions)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "extrn");
    credence_assert(node.has_key("left"));
    auto left_child_node = node["left"];
    for (auto& ident : left_child_node.array_range()) {
        auto name = ident["root"].to_string();
        if (context_.globals_.is_defined(name)) {
            // is this a union extrn?
            if (!context_.globals_.is_pointer(name)) {
                auto global_symbol = context_.globals_.get_symbol_by_name(name);
                auto union_symbol = std::get<std::string>(global_symbol.first);
                context_.symbols_.set_symbol_by_name(name, global_symbol);
                if (context_.unions_.contains(union_symbol)) {
                    instructions.emplace_back(
                        make_quadruple(Instruction::GLOBL, name, union_symbol));
                }
            } else {
                auto global_symbol =
                    context_.globals_.get_pointer_by_name(name);
                context_.symbols_.set_symbol_by_name(name, global_symbol);
                instructions.emplace_back(
                    make_quadruple(Instruction::GLOBL, name));
            }
        } else {
            context_.ita_error("symbol not defined in global scope", name);
        }
    }
}

/**
 * @brief Symbol construction from union declaration statements
 */
void Statement_Builder::build_from_union_statement(Node const& node,
    Instructions& instructions)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "union");
    auto symbol = node["left"].to_string();
    for (auto const& lvalue : node["right"].array_range()) {
        auto name = lvalue["root"].to_string();
        context_.symbols_.set_symbol_by_name(
            name, language::literal::NULL_LITERAL);
        instructions.emplace_back(
            make_quadruple(Instruction::LOCL, name, symbol));
    }
}

/**
 * @brief Symbol construction from auto declaration statements
 */
void Statement_Builder::build_from_auto_statement(Node const& node,
    Instructions& instructions)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "auto");
    credence_assert(node.has_key("left"));
    auto left_child_node = node["left"];
    for (auto& ident : left_child_node.array_range()) {
        m::match(ident["node"].to_string())(
            m::pattern | "lvalue" =
                [&] {
                    auto name = ident["root"].to_string();
#ifndef CREDENCE_TEST
                    if (context_.symbols_.is_defined(name))
                        context_.ita_error(
                            "identifier is already defined in auto "
                            "declaration",
                            name);

#endif
                    instructions.emplace_back(
                        make_quadruple(Instruction::LOCL, name));
                    context_.symbols_.set_symbol_by_name(
                        name, language::literal::NULL_LITERAL);
                },
            m::pattern | "vector_lvalue" =
                [&] {
                    auto size = ident["left"]["root"].to_int();
                    auto name = ident["root"].to_string();
#ifndef CREDENCE_TEST
                    if (context_.symbols_.is_defined(name))
                        context_.ita_error(
                            "identifier is already defined in auto "
                            "declaration",
                            name);

#endif
                    instructions.emplace_back(
                        make_quadruple(Instruction::LOCL, name));
                    context_.symbols_.set_symbol_by_name(name,
                        {
                            static_cast<unsigned char>('0'),
                            { "byte", size }
                    });
                },
            m::pattern | "indirect_lvalue" =
                [&] {
                    auto name = ident["left"]["root"].to_string();
#ifndef CREDENCE_TEST
                    if (context_.symbols_.is_defined(name))
                        context_.ita_error(
                            "identifier is already defined in auto "
                            "declaration",
                            name);

#endif
                    instructions.emplace_back(make_quadruple(
                        Instruction::LOCL, fmt::format("*{}", name)));
                    context_.symbols_.set_symbol_by_name(
                        name, language::literal::WORD_LITERAL);
                });
    }
}

/**
 * @brief Construct a set of ita instructions from an rvalue statement
 */
Instructions Statement_Builder::build_from_rvalue_statement(Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "rvalue");
    credence_assert(node.has_key("left"));
    auto statement = node["left"];
    return ast_to_ita_instructions(context_.symbols_,
        statement,
        context_.internal_symbols_,
        &context_.temporary,
        &context_.identifier,
        true)
        .first;
}

} // namespace credence::ir
