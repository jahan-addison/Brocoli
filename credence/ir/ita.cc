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

#include <credence/ir/ita.h>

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
 * @brief Construct a set of ita instructions from a program's definitions and
 * declarations
 *
 *  The definitions are the left-hand-side of the program node, and the
 *  declarations are its right-hand-side.
 *
 *   Program grammar:
 *
 *     program : ( definition | declaration ) *
 *
 *     definition : function_definition
 *         | union_definition
 *         | vector_definition
 *
 *     declaration : union_declaration
 *         | variable_declaration
 *
 *  Vector definitions and global variables are scanned first, and a global
 *  variable is a vector of one element
 */
Instructions ITA::build_from_definitions(Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "program");
    Instructions instructions{};
    auto definitions = node["left"].array_range();
    for (auto& definition : definitions) {
        if (definition["node"].to_string() == "vector_definition")
            build_from_vector_definition(definition);
        if (definition["node"].to_string() == "union_definition")
            build_from_union_definition(definition);
    }
    if (node.has_key("right"))
        for (auto& declaration : node["right"].array_range()) {
            if (declaration["root"].to_string() == "variable") {
                auto name = declaration["left"].to_string();
                // a global variable with no initial value is unset
                if (declaration["right"].to_deque().empty())
                    globals_.set_symbol_by_name(name,
                        std::vector<language::literal::Literal>{
                            language::literal::NULL_LITERAL });
                else
                    build_from_global_vector(name, 1, declaration["right"]);
            }
            if (declaration["root"].to_string() == "union") {
                auto symbol = declaration["left"].to_string();
                auto name = declaration["right"][0]["root"].to_string();
                globals_.set_symbol_by_name(name,
                    language::literal::Literal{
                        symbol, std::make_pair("word", sizeof(void*)) });
            }
        }
    for (auto& definition : definitions) {
        if (definition["node"].to_string() == "function_definition") {
            auto function_instructions =
                build_from_function_definition(definition);
            ir::insert(instructions, function_instructions);
        }
    }
    ir::insert(instructions_, instructions);
    return instructions;
}

/**
 * @brief Construct a set of ita instructions from a function definition
 */
Instructions ITA::build_from_function_definition(Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "function_definition");
    Instructions instructions{};
    auto name = node["root"].to_string();
    auto parameters = node["left"];
    Parameters parameter_lvalues{};
    auto block = node["right"];

    symbols_.set_symbol_by_name(name, language::literal::WORD_LITERAL);

    if (parameters.JSON_type() == util::AST_Node::Class::Array and
        !parameters.to_deque().front().is_null()) {
        for (auto& ident : parameters.array_range()) {
            m::match(ident["node"].to_string())(
                m::pattern | "lvalue" =
                    [&] {
                        parameter_lvalues.emplace_back(
                            ident["root"].to_string());
                        symbols_.set_symbol_by_name(ident["root"].to_string(),
                            language::literal::NULL_LITERAL);
                    },
                m::pattern | "vector_lvalue" =
                    [&] {
                        parameter_lvalues.emplace_back(
                            ident["root"].to_string());
                        auto size = ident["left"]["root"].to_int();
                        symbols_.set_symbol_by_name(ident["root"].to_string(),
                            {
                                static_cast<unsigned char>('0'),
                                { "byte", size }
                        });
                    },
                m::pattern | "indirect_lvalue" =
                    [&] {
                        parameter_lvalues.emplace_back(fmt::format(
                            "*{}", ident["left"]["root"].to_string())),
                            symbols_.set_symbol_by_name(
                                ident["left"]["root"].to_string(),
                                language::literal::WORD_LITERAL);
                    });
        }
    }

    auto label = build_function_label_from_parameters(
        node["root"].to_string(), parameter_lvalues);

    instructions.emplace_back(make_quadruple(Instruction::LABEL, label));
    instructions.emplace_back(make_quadruple(Instruction::FUNC_START));

    make_root_branch();

    auto block_instructions =
        statements_.build_from_block_statement(block, true);

    ir::insert(instructions, block_instructions);

    instructions.emplace_back(make_quadruple(Instruction::FUNC_END));

    detail::erase_unreachable_goto_instructions(instructions);

    // clear symbols from function scope
    symbols_.clear();

    return instructions;
}

/**
 * @brief Build the function label from a parameter pack
 *  Example:
 *     __main(argc,argv):
 */
constexpr std::string ITA::build_function_label_from_parameters(
    std::string_view name,
    Parameters const& parameters)
{

    auto label = std::string{ "__" };
    label.append(name);
    label.append("(");
    if (!parameters.empty()) {
        for (auto it = parameters.begin(); it != parameters.end(); it++) {
            label.append(*it);
            if (it != parameters.end() - 1)
                label.append(",");
        }
    }
    label.append(")");
    return label;
}

/**
 * @brief Construct ita instructions from a vector definition
 */
void ITA::build_from_vector_definition(Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "vector_definition");
    credence_assert(node.has_key("right"));
    auto size = node.has_key("left")
                    ? static_cast<std::size_t>(node["left"]["root"].to_int())
                    : node["right"].to_deque().size();
    build_from_global_vector(node["root"].to_string(), size, node["right"]);
}

/**
 * @brief Construct ita instructions from a union definition
 */
void ITA::build_from_union_definition(Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "union_definition");
    std::string name = node["root"].to_string();
    auto tag_nodes = node["left"];
    Symbol_Table<> tags{};

    symbols_.set_symbol_by_name(name, language::literal::WORD_LITERAL);

    for (auto const& tag : tag_nodes.array_range()) {
        credence_assert_equal(tag["node"].to_string(), "tag");
        std::string tag_name = tag["root"].to_string();
        language::literal::Array values{};
        for (auto const& tag_value : tag["left"].array_range()) {
            auto rvalue = language::Lowering::lower(
                tag_value, internal_symbols_, symbols_, globals_);
            auto typed_rvalue =
                std::get<language::literal::Literal>(rvalue.value);
            values.emplace_back(typed_rvalue);
        }
        tags.set_symbol_by_name(tag_name, values);
    }

    unions_.insert(name, tags);
}

/**
 * @brief Construct a global vector of a size and its values
 */
void ITA::build_from_global_vector(std::string const& name,
    std::size_t size,
    Node const& values)
{
    auto const& right_child_node = values;
    std::vector<language::literal::Literal> values_at{};

    if (std::cmp_not_equal(size, right_child_node.to_deque().size()))
        ita_error(
            fmt::format(
                "invalid vector definition, right-hand-side allocation of "
                "\"{}\" items is out of range; expected no more than "
                "\"{}\" "
                "items ",
                right_child_node.to_deque().size(),
                size),
            name);

    globals_.set_symbol_by_name(name, values_at);
    for (auto& child_node : right_child_node.array_range()) {
        auto rvalue = language::Lowering::lower(
            child_node, internal_symbols_, symbols_, globals_);
        auto typed_rvalue = std::get<language::literal::Literal>(rvalue.value);
        values_at.emplace_back(typed_rvalue);
    }

    globals_.set_symbol_by_name(name, values_at);
}

} // namespace credence::ir
