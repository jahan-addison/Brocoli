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

#include "printer.h"

#include "literal.h"       // for literal_to_string
#include "operators.h"     // for operator_to_string
#include <algorithm>       // for transform
#include <cctype>          // for toupper
#include <credence/util.h> // for AST_Node, overload
#include <easyjson.h>      // for JSON
#include <fmt/format.h>    // for format
#include <fmt/ranges.h>    // for join
#include <iterator>        // for back_inserter
#include <ostream>         // for ostream
#include <string>          // for basic_string, string
#include <string_view>     // for string_view
#include <utility>         // for pair
#include <variant>         // for visit, monostate
#include <vector>          // for vector

namespace credence::language {

namespace {

constexpr std::string_view k_branch = "├── ";
constexpr std::string_view k_last_branch = "└── ";
constexpr std::string_view k_trunk = "│   ";
constexpr std::string_view k_gap = "    ";

using Node = util::AST_Node;
using Kind = hir::Data_Kind::Kind;

/**
 * @brief Check if a value of the AST is a node, an object with a `node` key
 */
bool is_ast_node(Node const& value)
{
    return value.JSON_type() == Node::Class::Object and value.has_key("node");
}

/**
 * @brief Get a scalar of the AST as text, where an operator list, `["="]`,
 * is its operators
 *
 * A string literal keeps its own quotes, and any other string is quoted
 */
std::string ast_scalar_to_string(Node const& value)
{
    if (value.JSON_type() == Node::Class::String) {
        auto text = value.to_string();
        if (!text.starts_with("\\\""))
            return fmt::format("\"{}\"", text);
        std::string literal{};
        for (std::size_t i = 0; i < text.size(); i++) {
            if (text[i] == '\\' and i + 1 < text.size() and
                (text[i + 1] == '"' or text[i + 1] == '\\'))
                i++;
            literal += text[i];
        }
        return literal;
    }
    if (value.JSON_type() != Node::Class::Array)
        return value.dump();
    std::string operators{};
    for (auto const& element : value.array_range())
        operators += (operators.empty() ? "" : " ") + element.to_string();
    return operators;
}

/**
 * @brief Add each node of a value of the AST to the children of a node
 *
 * A value is a node, or a list of nodes and lists, where a null is an
 * absent part, such as the else block of an if
 */
void add_ast_children(Node const& value, std::vector<Node>& children)
{
    if (is_ast_node(value))
        children.emplace_back(value);
    else if (value.JSON_type() == Node::Class::Array)
        for (auto const& element : value.array_range())
            add_ast_children(element, children);
}

/**
 * @brief Print a tree from its root, where each node is a label and children
 */
template<typename T, typename Branches>
void print_tree(std::ostream& os,
    T const& node,
    Branches const& branches,
    std::string const& prefix = {},
    bool last = true,
    bool root = true)
{
    auto [label, children] = branches(node);
    if (root)
        os << label << '\n';
    else
        os << prefix << (last ? k_last_branch : k_branch) << label << '\n';
    auto child_prefix =
        root ? prefix : prefix + std::string{ last ? k_gap : k_trunk };
    for (std::size_t i = 0; i < children.size(); i++)
        print_tree(os,
            children[i],
            branches,
            child_prefix,
            i + 1 == children.size(),
            false);
}

/**
 * @brief Get the label and children of an AST node
 *
 * A scalar root, left, or right is part of the label, such as the name of a
 * function, and a node or list of nodes is a child
 */
std::pair<std::string, std::vector<Node>> ast_branches(Node const& node)
{
    std::vector<Node> children{};
    if (!is_ast_node(node))
        return { ast_scalar_to_string(node), children };
    auto label = node["node"].to_string();
    for (auto const* key : { "root", "left", "right" }) {
        if (!node.has_key(key))
            continue;
        auto const& value = node[key];
        bool scalar = value.JSON_type() != Node::Class::Object and
                      value.JSON_type() != Node::Class::Array and
                      not value.is_null();
        bool operators =
            value.JSON_type() == Node::Class::Array and
            not value.to_deque().empty() and
            value.to_deque().front().JSON_type() == Node::Class::String;
        if (scalar or operators)
            label += " " + ast_scalar_to_string(value);
        else
            add_ast_children(value, children);
    }
    return { label, children };
}

/**
 * @brief Get the label and children of an HIR expression
 */
std::pair<std::string, std::vector<Kind>> hir_branches(Kind const& kind)
{
    std::vector<Kind> children{};
    std::string label{};
    std::visit(util::overload{ [&](std::monostate) { label = "<empty>"; },
                   [&](hir::Data_Kind::Pointer const& pointer) {
                       label = "pointer";
                       if (pointer)
                           children.emplace_back(pointer->value);
                   },
                   [&](literal::Array const& array) {
                       label = "array";
                       children.assign(array.begin(), array.end());
                   },
                   [&](literal::Literal const& value) {
                       auto text = literal::literal_to_string(value);
                       // the tuple is in parentheses, `(5:int:4)`, which the
                       // label and the one-line form already add
                       if (text.starts_with('(') and text.ends_with(')'))
                           text = text.substr(1, text.size() - 2);
                       label = "literal " + text;
                   },
                   [&](hir::Data_Kind::LValue const& lvalue) {
                       label = "lvalue " + lvalue.first;
                   },
                   [&](hir::Data_Kind::Symbol const& symbol) {
                       label = "symbol";
                       children.emplace_back(symbol.first);
                       if (symbol.second)
                           children.emplace_back(symbol.second->value);
                   },
                   [&](hir::Data_Kind::Unary const& unary) {
                       label = "unary " + type::operator_to_string(unary.first);
                       if (unary.second)
                           children.emplace_back(unary.second->value);
                   },
                   [&](hir::Data_Kind::Relation const& relation) {
                       label = "relation " +
                               type::operator_to_string(relation.first);
                       for (auto const& operand : relation.second)
                           if (operand)
                               children.emplace_back(operand->value);
                   },
                   [&](hir::Data_Kind::Function const& function) {
                       label = "function " + function.first.first;
                       for (auto const& argument : function.second)
                           if (argument)
                               children.emplace_back(argument->value);
                   } },
        kind);
    return { label, children };
}

} // namespace

void print_ast(std::ostream& os, util::AST_Node const& node)
{
    print_tree(os, node, ast_branches);
}

void print_hir(std::ostream& os, hir::Data_Kind::Kind const& kind)
{
    print_tree(os, kind, hir_branches);
}

std::string hir_to_string(hir::Data_Kind::Kind const& kind)
{
    auto [label, children] = hir_branches(kind);
    auto space = label.find(' ');
    auto name = label.substr(0, space);
    name[0] = static_cast<char>(std::toupper(name[0]));
    if (name == "Lvalue")
        name = "LValue";
    std::vector<std::string> arguments{};
    if (space != std::string::npos)
        arguments.emplace_back(label.substr(space + 1));
    std::ranges::transform(children,
        std::back_inserter(arguments),
        [](Kind const& child) { return hir_to_string(child); });
    if (arguments.empty())
        return name;
    return fmt::format("{}({})", name, fmt::join(arguments, ", "));
}

} // namespace credence::language
