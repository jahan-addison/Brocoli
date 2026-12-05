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

#include <credence/error.h> // for credence_assert_equal, credence_error
#include <credence/ir/instruction.h>         // for Instruction, make_quadruple
#include <credence/ir/temporary/temporary.h> // for ast_to_ita_instructions
#include <credence/language/hir/hir.h>       // for data_kind_to_string
#include <credence/language/lowering.h>      // for Lowering
#include <easyjson.h>                        // for JSON
#include <fmt/format.h>                      // for format
#include <tuple>                             // for get
#include <variant>                           // for get

namespace credence::ir::statement {

/**
 * @brief Construct ita instructions from a label statement
 */
Instructions build_from_label_statement(Node const& node)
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
Instructions build_from_goto_statement(Context const& context, Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "goto");
    credence_assert(node.has_key("left"));
    Instructions instructions{};
    language::Lowering lowering{ context.internal_symbols_, context.symbols_ };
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
 * @brief Construct a set of ita instructions from a return statement
 */
Instructions build_from_return_statement(Context& context, Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "return");
    credence_assert(node.has_key("left"));
    Instructions instructions{};
    auto return_statement = node["left"];
    auto return_instructions = ast_to_ita_instructions(context.symbols_,
        return_statement,
        context.internal_symbols_,
        &context.temporary,
        &context.identifier);
    ir::insert(instructions, return_instructions.first);
    // a call's return value, e.g. `return(f(x));`
    if (!instructions.empty() and
        (std::get<Instruction>(instructions.back()) == Instruction::POP or
            std::get<Instruction>(instructions.back()) == Instruction::CALL))
        instructions.emplace_back(
            ir::make_temporary(&context.temporary, "RET"));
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
    if (context.branch.get_root_branch().has_value())
        instructions.emplace_back(make_quadruple(Instruction::GOTO,
            std::get<1>(context.branch.get_root_branch().value()),
            ""));
    return instructions;
}

} // namespace credence::ir::statement
