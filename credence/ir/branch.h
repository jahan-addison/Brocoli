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

#include <credence/error.h> // for credence_assert, credence_assert_equal
#include <credence/ir/instruction.h> // for Quadruple, Instructions, make_temporary
#include <credence/util.h>           // for range_contains, to_constexpr_string
#include <optional>                  // for optional
#include <stack>                     // for stack
#include <string>                    // for basic_string, string
#include <string_view>               // for string_view
#include <utility>                   // for pair

/****************************************************************************
 * ITA Branches
 *
 * The branch state of the ITA. Each `if`, `while`, and `case` pushes the
 * label its body jumps back to when it ends, and `_L1` is the root branch,
 * the end of the function.
 *
 *  Example:
 *
 *    if (x > 1) {
 *      x = 1;
 *    }
 *
 *  Becomes:
 *
 *  _L2:
 *    _t5 = x > (1:int:4);
 *    IF _t5 GOTO _L4;
 *  _L3:
 *  _L1:
 *    LEAVE;
 *  _L4:
 *    x = (1:int:4);
 *    GOTO _L3;
 *
 ****************************************************************************/

namespace credence::ir::detail {

/**
 * @brief An object of branch state during ITA construction,
 * including a return label stack and passing of instructions
 */
class Branch
{
  public:
    Branch() = delete;
    ~Branch() = default;
    explicit Branch(int* temporary)
        : temporary(temporary)
    {
    }

  public:
    using Last_Branch = std::optional<Quadruple>;
    using Branch_Comparator = std::pair<std::string, Instructions>;
    using Branch_Instructions = std::pair<Instructions, Instructions>;

  public:
    static constexpr auto BRANCH_STATEMENTS = { "if", "while", "case" };

  public:
    constexpr static bool is_branching_statement(std::string_view s);
    constexpr static bool last_instruction_is_jump(Quadruple const& inst);

  public:
    /**
     * @brief Construct root branch label and set to root block
     */
    constexpr inline void set_root_branch(int* temporary_index)
    {
        if (level == 1) {
            // _L1 label is reserved for function scope resume
            root_branch = make_quadruple(Instruction::LABEL,
                std::string{ "_L" } +
                    util::to_constexpr_string<int>(++(*temporary_index)),
                "");
            set_block_to_root();
        }
    }
    void increment_branch_level();
    void decrement_branch_level(bool not_branching = false);
    constexpr void teardown();
    Last_Branch get_parent_branch(bool last = false);
    constexpr inline bool is_root_level() { return level == 1; }
    constexpr inline bool is_branch_level() { return level > 1; }
    constexpr inline void set_block_to_root() { block_level = root_branch; }
    constexpr inline Last_Branch get_root_branch() { return root_branch; }

  public:
    std::stack<Last_Branch> stack{};

  private:
    Last_Branch root_branch;
    Last_Branch block_level;
    bool is_branching = false;
    int level = 1;
    int* temporary;
};

/**
 * @brief Check if AST node is a branch statement node
 */
constexpr inline bool Branch::is_branching_statement(std::string_view s)
{
    return util::range_contains(s, BRANCH_STATEMENTS);
}

/**
 * @brief Check if a Quadruple instruction is Instruction::GOTO
 */
constexpr inline bool Branch::last_instruction_is_jump(Quadruple const& inst)
{
    return std::get<0>(inst) == Instruction::GOTO;
}

/**
 * @brief Increment branch level, create return label and add to branch
 * stack
 */
inline void Branch::increment_branch_level()
{
    is_branching = true;
    level++;
    block_level = ir::make_temporary(temporary);
    stack.emplace(block_level);
}

/**
 * @brief Decrement branch level and pop branch label off the stack
 */
inline void Branch::decrement_branch_level(bool not_branching)
{
    credence_assert(level > 1);
    credence_assert(!stack.empty());
    level--;
    if (not_branching)
        is_branching = false;
    stack.pop();
}

/**
 * @brief Set branching to false, branching is complete
 */
constexpr inline void Branch::teardown()
{
    credence_assert_equal(level, 1);
    is_branching = false;
}

/**
 * @brief Get a parent branch or the root branch label from the stack
 */
inline Branch::Last_Branch Branch::get_parent_branch(bool last)
{
    credence_assert(root_branch.has_value());
    if (last and stack.size() > 1) {
        auto top = stack.top();
        stack.pop();
        auto previous = stack.top();
        stack.emplace(top);
        return previous;
    } else
        return stack.empty() ? root_branch : stack.top();
}

} // namespace credence::ir::detail
