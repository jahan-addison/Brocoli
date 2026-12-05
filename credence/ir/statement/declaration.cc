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

#include <credence/error.h>            // for credence_assert_equal
#include <credence/ir/instruction.h>   // for Instruction, make_quadruple
#include <credence/language/literal.h> // for WORD_LITERAL, NULL_LITERAL
#include <credence/symbol.h>           // for Symbol_Table
#include <easyjson.h>                  // for JSON
#include <fmt/format.h>                // for format
#include <matchit.h>                   // for pattern, PatternHelper, match
#include <string>                      // for basic_string, string
#include <variant>                     // for get

namespace credence::ir::statement {

namespace m = matchit;

/**
 * @brief Symbol construction from auto declaration statements
 */
void build_from_auto_statement(Context& context,
    Node const& node,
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
                    if (context.symbols_.is_defined(name))
                        context.ita_error(
                            "identifier is already defined in auto "
                            "declaration",
                            name);

#endif
                    instructions.emplace_back(
                        make_quadruple(Instruction::LOCL, name));
                    context.symbols_.set_symbol_by_name(
                        name, language::literal::NULL_LITERAL);
                },
            m::pattern | "vector_lvalue" =
                [&] {
                    auto size = ident["left"]["root"].to_int();
                    auto name = ident["root"].to_string();
#ifndef CREDENCE_TEST
                    if (context.symbols_.is_defined(name))
                        context.ita_error(
                            "identifier is already defined in auto "
                            "declaration",
                            name);

#endif
                    instructions.emplace_back(
                        make_quadruple(Instruction::LOCL, name));
                    context.symbols_.set_symbol_by_name(name,
                        {
                            static_cast<unsigned char>('0'),
                            { "byte", size }
                    });
                },
            m::pattern | "indirect_lvalue" =
                [&] {
                    auto name = ident["left"]["root"].to_string();
#ifndef CREDENCE_TEST
                    if (context.symbols_.is_defined(name))
                        context.ita_error(
                            "identifier is already defined in auto "
                            "declaration",
                            name);

#endif
                    instructions.emplace_back(make_quadruple(
                        Instruction::LOCL, fmt::format("*{}", name)));
                    context.symbols_.set_symbol_by_name(
                        name, language::literal::WORD_LITERAL);
                });
    }
}

/**
 * @brief Symbol construction from extrn declaration statements
 */
void build_from_extrn_statement(Context& context,
    Node const& node,
    Instructions& instructions)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "extrn");
    credence_assert(node.has_key("left"));
    auto left_child_node = node["left"];
    for (auto& ident : left_child_node.array_range()) {
        auto name = ident["root"].to_string();
        if (context.globals_.is_defined(name)) {
            // is this a union extrn?
            if (!context.globals_.is_pointer(name)) {
                auto global_symbol = context.globals_.get_symbol_by_name(name);
                auto union_symbol = std::get<std::string>(global_symbol.first);
                context.symbols_.set_symbol_by_name(name, global_symbol);
                if (context.unions_.contains(union_symbol)) {
                    instructions.emplace_back(
                        make_quadruple(Instruction::GLOBL, name, union_symbol));
                }
            } else {
                auto global_symbol = context.globals_.get_pointer_by_name(name);
                context.symbols_.set_symbol_by_name(name, global_symbol);
                instructions.emplace_back(
                    make_quadruple(Instruction::GLOBL, name));
            }
        } else {
            context.ita_error("symbol not defined in global scope", name);
        }
    }
}

/**
 * @brief Symbol construction from union declaration statements
 */
void build_from_union_statement(Context& context,
    Node const& node,
    Instructions& instructions)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "union");
    auto symbol = node["left"].to_string();
    for (auto const& lvalue : node["right"].array_range()) {
        auto name = lvalue["root"].to_string();
        context.symbols_.set_symbol_by_name(
            name, language::literal::NULL_LITERAL);
        instructions.emplace_back(
            make_quadruple(Instruction::LOCL, name, symbol));
    }
}

} // namespace credence::ir::statement
