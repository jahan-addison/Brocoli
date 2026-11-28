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

#include <credence/ir/branch.h>      // for Branch
#include <credence/ir/context.h>     // for Context
#include <credence/ir/instruction.h> // for Instructions, Quadruple
#include <credence/util.h> // for AST_Node, CREDENCE_PRIVATE_UNLESS_TESTED
#include <deque>           // for deque
#include <easyjson.h>      // for JSON
#include <optional>        // for nullopt
#include <string>          // for basic_string, string
#include <string_view>     // for string_view
#include <utility>         // for make_pair

/****************************************************************************
 * ITA Statements
 *
 * Translates the statements of a block into ITA instructions. A branching
 * statement returns its jump, which stays inline, and its body, which is
 * deferred after the function's `LEAVE`, and an expression is lowered by
 * ast_to_ita_instructions in temporary.h.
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

/**
 * @brief Statement builder of the ITA, the layer above its context
 */
class Statement_Builder
{
  public:
    using Node = util::AST_Node;
    using Branch_Instructions = detail::Branch::Branch_Instructions;

  public:
    explicit Statement_Builder(detail::Context& context)
        : context_(context)
    {
    }

    // the builder refers to its context, so a copy or move would refer to
    // its source's
    Statement_Builder(Statement_Builder const&) = delete;
    Statement_Builder& operator=(Statement_Builder const&) = delete;
    Statement_Builder(Statement_Builder&&) = delete;
    Statement_Builder& operator=(Statement_Builder&&) = delete;
    ~Statement_Builder() = default;

  public:
    Instructions build_from_block_statement(Node const& node,
        bool root_function_scope = false);

    // clang-format off
  private:
    void build_statement_setup_branches(
        std::string_view type,
        Instructions& instructions);
    void build_statement_teardown_branches(
        std::string_view type,
        Instructions& instructions);

  CREDENCE_PRIVATE_UNLESS_TESTED:
    Branch_Instructions build_from_switch_statement(
        Node const& node);
    Branch_Instructions build_from_case_statement(
        Node const& node,
        std::string const& switch_label,
        detail::Branch::Last_Branch const& tail);
    Branch_Instructions build_from_while_statement(
        Node const& node);
    Branch_Instructions build_from_if_statement(
        Node const& node);

  CREDENCE_PRIVATE_UNLESS_TESTED:
    Instructions build_from_label_statement(Node const& node);
    Instructions build_from_goto_statement(Node const& node);
    Instructions build_from_return_statement(Node const& node);

  CREDENCE_PRIVATE_UNLESS_TESTED:
    void build_from_auto_statement(
        Node const& node,
        Instructions& instructions);
    void build_from_extrn_statement(
        Node const& node,
        Instructions& instructions);

  CREDENCE_PRIVATE_UNLESS_TESTED:
    Instructions build_from_rvalue_statement(Node const& node);

  private:
    void insert_branch_block_instructions(
        Node const& block,
        Instructions& branch_instructions);
    void insert_branch_jump_and_resume_instructions(
        Node const& block,
        Instructions& predicate_instructions,
        Instructions& branch_instructions,
        Quadruple const& label,
        detail::Branch::Last_Branch const& tail = std::nullopt);

    std::string build_from_branch_comparator_rvalue(
        Node const& block,
        Instructions& instructions);
    // clang-format on

  private:
    static Branch_Instructions make_statement_instructions()
    {
        return std::make_pair(Instructions{}, Instructions{});
    }

  private:
    detail::Context& context_;
};

} // namespace credence::ir
