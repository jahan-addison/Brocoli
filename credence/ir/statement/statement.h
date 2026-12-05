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

#pragma once

#include <credence/ir/branch.h>      // for Branch, Last_Branch
#include <credence/ir/context.h>     // for ITA_Context
#include <credence/ir/instruction.h> // for Instructions, Quadruple
#include <credence/util.h>           // for AST_Node
#include <deque>                     // for deque
#include <easyjson.h>                // for JSON
#include <optional>                  // for nullopt
#include <string>                    // for basic_string, string
#include <string_view>               // for string_view
#include <utility>                   // for make_pair

/****************************************************************************
 * ITA Statements
 *
 * Constructs ITA instructions from the statements of a block. The jump of a
 * branching statement stays inline, and its body is deferred after the
 * function's `LEAVE`. Expressions are lowered in temporary/temporary.h.
 *
 *  Example:
 *
 *    auto x;
 *    x = 5;
 *    return(x);
 *
 *  Becomes:
 *
 *    LOCL x;
 *    x = (5:int:4);
 *    RET x;
 *
 ****************************************************************************/

namespace credence::ir {

namespace detail {

/**
 * @brief Create a statement AST from an rvalue statement or others
 */
inline util::AST_Node make_block_statement(
    std::deque<util::AST_Node> const& blocks)
{
    auto block_statement = util::AST::object();
    block_statement["node"] = util::AST_Node{ "statement" };
    block_statement["root"] = util::AST_Node{ "block" };
    block_statement["left"] = util::AST_Node{ blocks };

    return block_statement;
}

/**
 * @brief Create a statement AST from an rvalue statement or others
 */
inline util::AST_Node make_block_statement(util::AST_Node const& block)
{
    auto block_statement = util::AST::object();
    block_statement["node"] = util::AST_Node{ "statement" };
    block_statement["root"] = util::AST_Node{ "block" };
    block_statement["left"].append(block);
    return block_statement;
}

} // namespace detail

namespace statement {

using Context = detail::ITA_Context;
using Node = util::AST_Node;
using Branch_Instructions = detail::Branch::Branch_Instructions;

/**
 * @brief Create the inline and the deferred instructions of a statement
 */
inline Branch_Instructions make_statement_instructions()
{
    return std::make_pair(Instructions{}, Instructions{});
}

// block
Instructions build_from_block_statement(Context& context,
    Node const& node,
    bool root_function_scope = false);
void build_statement_setup_branches(Context& context,
    std::string_view type,
    Instructions& instructions);
void build_statement_teardown_branches(Context& context,
    std::string_view type,
    Instructions& instructions);

// branch
Branch_Instructions build_from_if_statement(Context& context, Node const& node);
Branch_Instructions build_from_while_statement(Context& context,
    Node const& node);
Branch_Instructions build_from_switch_statement(Context& context,
    Node const& node);
Branch_Instructions build_from_case_statement(Context& context,
    Node const& node,
    std::string const& switch_label,
    detail::Branch::Last_Branch const& tail);
void insert_branch_block_instructions(Context& context,
    Node const& block,
    Instructions& branch_instructions);
void insert_branch_jump_and_resume_instructions(Context& context,
    Node const& block,
    Instructions& predicate_instructions,
    Instructions& branch_instructions,
    Quadruple const& label,
    detail::Branch::Last_Branch const& tail = std::nullopt);
std::string build_from_branch_comparator_rvalue(Context& context,
    Node const& block,
    Instructions& instructions);

// jump
Instructions build_from_label_statement(Node const& node);
Instructions build_from_goto_statement(Context const& context,
    Node const& node);
Instructions build_from_return_statement(Context& context, Node const& node);

// declaration
void build_from_auto_statement(Context& context,
    Node const& node,
    Instructions& instructions);
void build_from_extrn_statement(Context& context,
    Node const& node,
    Instructions& instructions);
void build_from_union_statement(Context& context,
    Node const& node,
    Instructions& instructions);

// rvalue
Instructions build_from_rvalue_statement(Context& context, Node const& node);

} // namespace statement

} // namespace credence::ir
