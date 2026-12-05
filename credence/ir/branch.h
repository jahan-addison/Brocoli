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
#include <cstddef>                   // for size_t
#include <initializer_list>          // for initializer_list
#include <optional>                  // for optional
#include <stack>                     // for stack
#include <string>                    // for basic_string, string
#include <string_view>               // for string_view
#include <utility>                   // for pair

/****************************************************************************
 * ITA Branches
 *
 * Branch state of the ITA. Each `if`, `while`, and `case` pushes the label
 * its body jumps back to, and `_L1` is reserved for the end of the function.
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

// statements with a body that resumes at a label when it ends
constexpr auto k_branch_statements = { "if", "while", "case" };

/**
 * @brief Check if a statement has a body that resumes at a label
 */
constexpr bool is_branching_statement(std::string_view s)
{
    return util::range_contains(s, k_branch_statements);
}

/**
 * @brief Check if a Quadruple instruction is Instruction::GOTO
 */
constexpr bool last_instruction_is_jump(Quadruple const& inst)
{
    return std::get<0>(inst) == Instruction::GOTO;
}

/**
 * @brief Branch state during ITA construction, the label stack and the branch
 * level
 *
 * Entering a branch raises the level and pushes its label, and leaving it
 * pops its label and the label it resumes at, then lowers the level, so the
 * stack and the level move together. The root branch, `_L1`, is the end of the
 * function, under every other label
 */
class Branch
{
  public:
    Branch() = delete;
    Branch(Branch const&) = delete;
    Branch& operator=(Branch const&) = delete;
    Branch(Branch&&) = delete;
    Branch& operator=(Branch&&) = delete;
    ~Branch() = default;
    explicit Branch(int* temporary)
        : temporary_(temporary)
    {
    }

  public:
    using Last_Branch = std::optional<Quadruple>;
    using Branch_Instructions = std::pair<Instructions, Instructions>;

  public:
    /**
     * @brief Construct the root branch label of a function, `_L1`
     */
    constexpr void set_root_branch()
    {
        if (level_ == 1)
            // _L1 label is reserved for function scope resume
            root_branch_ = ir::make_temporary(temporary_);
    }

    /**
     * @brief Enter a branching statement, and get the label pushed for it
     */
    Last_Branch enter_branch()
    {
        increment_branch_level();
        return stack_.top();
    }

    /**
     * @brief Push the label an `if` or `while` resumes at, popped when the
     * branch is left
     */
    void resume_at(Quadruple const& label) { stack_.emplace(label); }

    /**
     * @brief Leave a branching statement, and pop its label and the label it
     * resumes at
     */
    void leave_branch()
    {
        credence_assert(!stack_.empty());
        stack_.pop();
        decrement_branch_level();
    }

    /**
     * @brief Enter a switch, with the label it resumes at
     */
    void enter_switch(Last_Branch const& tail) { stack_.emplace(tail); }

    /**
     * @brief Leave a switch
     */
    void leave_switch()
    {
        credence_assert(!stack_.empty());
        stack_.pop();
    }

    /**
     * @brief Enter a case of a switch, with its label
     */
    void enter_case(Quadruple const& label) { stack_.emplace(label); }

    /**
     * @brief Leave a case of a switch, and get its label
     */
    Last_Branch leave_case()
    {
        credence_assert(!stack_.empty());
        auto label = stack_.top();
        stack_.pop();
        return label;
    }

    /**
     * @brief Check the branch is back at the function's level
     */
    constexpr void teardown() { credence_assert_equal(level_, 1); }

    /**
     * @brief Get a parent branch or the root branch label from the stack
     */
    Last_Branch get_parent_branch(bool last = false)
    {
        credence_assert(root_branch_.has_value());
        if (last and stack_.size() > 1) {
            auto top = stack_.top();
            stack_.pop();
            auto previous = stack_.top();
            stack_.emplace(top);
            return previous;
        } else
            return stack_.empty() ? root_branch_ : stack_.top();
    }

    constexpr Last_Branch get_root_branch() { return root_branch_; }

    /**
     * @brief Get the number of branch labels on the stack
     */
    std::size_t get_branch_depth() const { return stack_.size(); }

  private:
    /**
     * @brief Raise the branch level, and push a new label for the branch
     */
    void increment_branch_level()
    {
        level_++;
        stack_.emplace(ir::make_temporary(temporary_));
    }

    /**
     * @brief Lower the branch level, and pop the branch's label
     */
    void decrement_branch_level()
    {
        credence_assert(level_ > 1);
        credence_assert(!stack_.empty());
        level_--;
        stack_.pop();
    }

  private:
    std::stack<Last_Branch> stack_{};
    Last_Branch root_branch_;
    int level_{ 1 };
    int* temporary_;
};

} // namespace credence::ir::detail
