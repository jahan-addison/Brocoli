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

#include <algorithm>                      // for find
#include <credence/ir/instruction.h>      // for Instructions
#include <credence/language/hir/hir.h>    // for Data_Kind
#include <credence/language/literal.h>    // for Size
#include <credence/language/operators.h>  // for Operator, operator_to_string
#include <credence/language/precedence.h> // for Shunting_Yard
#include <credence/symbol.h>              // for Symbol_Table
#include <credence/util.h>                // for AST_Node, range_contains
#include <cstddef>                        // for size_t
#include <fmt/compile.h>                  // for format
#include <iterator>                       // for next
#include <ostream>                        // for ostream
#include <stack>                          // for stack
#include <string>                         // for basic_string, string
#include <string_view>                    // for string_view
#include <utility>                        // for pair
#include <vector>                         // for vector

/****************************************************************************
 * Temporary LValue Constructor
 *
 * A set of algorithms that construct temporary lvalues "_tX" that aid in
 * breaking expressions into 3- or 4- tuples for linear instructions. Uses the
 * rvalue queue from precedence.h of expressions, which should be ordered
 * by operator precedence.
 *
 *  Example:
 *
 *  main() {
 *    auto x;
 *    x = (5 + 5) * (6 + 6);
 *  }
 *
 *  Becomes:
 *
 *  __main:
 *   BeginFunc ;
 *.   _t1 = (5:int:4) + (5:int:4);
 *.   _t2 = (6:int:4) + (6:int:4);
 *.   _t3 = _t1 * _t2;
 *.   x = _t3;
 *   EndFunc ;
 *
 ****************************************************************************/

namespace credence::ir {

using Expression_Instructions = std::pair<ir::Instructions,
    language::precedence::detail::Shunting_Yard::Container>;
using Temporary_Instructions = std::pair<std::string, ir::Instructions>;

namespace temporary {

using Operand = language::hir::Data_Kind::Kind_Pointer;
using Operands = std::vector<Operand>;
using Operator = language::type::Operator;

/**
 * @brief Create a binary expression of two operands, `_t1 || _t2`
 */
constexpr std::string make_binary_temporary_string(std::string_view s1,
    Operator s2,
    std::string_view s3)
{
    using namespace fmt::literals;
    return fmt::format(
        "{} {} {}"_cf, s1, language::type::operator_to_string(s2), s3);
}

/**
 * @brief Create a unary expression of an operand, `~ 5`
 */
constexpr std::string make_unary_temporary_string(Operator s1,
    std::string_view s2)
{
    using namespace fmt::literals;
    return fmt::format("{} {}"_cf, language::type::operator_to_string(s1), s2);
}

/**
 * @brief Check if an operator is a post-increment or decrement
 */
constexpr bool is_post_unary_operator(Operator op)
{
    return op == Operator::POST_INC or op == Operator::POST_DEC;
}

/**
 * @brief Check if an operator changes its operand in place, `++x` or `x--`
 */
constexpr bool is_in_place_unary_operator(Operator op)
{
    const auto unary_types = { Operator::PRE_DEC,
        Operator::POST_DEC,
        Operator::PRE_INC,
        Operator::POST_INC };
    return util::range_contains(op, unary_types);
}

/**
 * @brief Operand stack and temporary stack, with the order values were pushed
 * to both
 */
class Operand_Stacks
{
  public:
    inline void push_operand(Operand const& operand)
    {
        operands_.emplace(operand);
        kinds_.emplace_back(false);
    }
    inline void push_temporary(std::string const& temporary)
    {
        temporaries_.emplace(temporary);
        kinds_.emplace_back(true);
    }
    inline void pop_operand()
    {
        operands_.pop();
        erase_last_kind(false);
    }
    inline void pop_temporary()
    {
        temporaries_.pop();
        erase_last_kind(true);
    }

    inline Operand& top_operand() { return operands_.top(); }
    inline std::string& top_temporary() { return temporaries_.top(); }
    inline std::size_t operand_count() const { return operands_.size(); }
    inline std::size_t temporary_count() const { return temporaries_.size(); }

    /**
     * @brief Check if the last value pushed is a temporary
     */
    inline bool last_is_temporary() const
    {
        return not kinds_.empty() and kinds_.back();
    }

    /**
     * @brief Check if the last two values pushed are operands
     */
    inline bool last_two_are_operands() const
    {
        return kinds_.size() >= 2 and not kinds_.back() and
               not kinds_[kinds_.size() - 2];
    }

  private:
    inline void erase_last_kind(bool temporary)
    {
        auto last = std::find(kinds_.rbegin(), kinds_.rend(), temporary);
        if (last != kinds_.rend())
            kinds_.erase(std::next(last).base());
    }

    std::stack<Operand> operands_{};
    std::stack<std::string> temporaries_{};
    // the order of values on both stacks, true for a temporary
    std::vector<bool> kinds_{};
};

/**
 * @brief Stacks, instructions, and temporary counter of an expression
 */
struct Context
{
    int* temporary_index{ nullptr };
    int parameters_size{ 0 };
    Operand_Stacks stacks{};
    Instructions instructions{};
};

/**
 * @brief
 * Binary and Unary operators and temporary stack to instructions
 *
 * Consider the expression `(x > 1 || x < 1)`
 *
 * In order to express this in a set of 3 or 4 expressions, we create the
 * following temporaries:
 *
 * clang-format off
 *
 *  _t1 = x > 1
 *  _t2 = x < 1
 *  _t3 = _t1 || _t2
 *
 * clang-format on
 *
 * The binary operation temporary is "_t3", which we return.
 *
 * We must also keep note of evaluated expressions, i.e wrapped in
 * parenthesis:
 *
 * `(5 + 5) * (6 * 6)`
 *
 * Becomes:
 *
 * clang-format off
 *
 * _t1 = (5:int:4) + (5:int:4);
 * _t2 = (6:int:4) + (6:int:4);
 * _t3 = _t1 * _t2;
 *
 * clang-format on
 *
 * If there is a stack of temporaries from a sub-expression in an operand,
 * we pop them and use the last temporary's identifier for the instruction
 * name of the top of the temporary stack.
 *
 * I.e., the sub-expressions `x > 1` and `x < 1` were popped off the
 * temporary stack, which were assigned _t1 and _t2, and used in _t3
 * for the final binary expression.
 */
// binary
void binary_operands_to_temporary_stack(Context& context, Operator op);
void binary_operands_balanced_temporary_stack(Context& context, Operator op);
void binary_operands_unbalanced_temporary_stack(Context& context, Operator op);
void binary_operands_from_operand_stack(Context& context,
    Operator op,
    int temporaries);
std::string insert_temporary_operand(Context& context,
    std::string const& operand);

// unary
void unary_operand_to_temporary_stack(Context& context, Operator op);

// assignment
void assignment_operands_to_temporary_stack(Context& context);

// call
void from_call_operands_to_temporary_instructions(Context& context,
    util::AST_Node const& details);
void from_push_operands_to_temporary_instructions(Context& context);

// operand
Temporary_Instructions instruction_temporary_from_expression_operand(
    Context& context,
    Operand& operand);
language::literal::Size insert_and_create_temporary_from_operand(
    Context& context,
    Operand& operand);
void insert_expression_value(Context& context);

} // namespace temporary

// each expression's queue for --dump-queue, when set
inline std::ostream* queue_dump_stream = nullptr;

Instructions queue_to_ita_instructions(
    language::precedence::detail::Shunting_Yard::Container const& queue,
    util::AST_Node const& details,
    int* temporary_index,
    bool statement = false);

Expression_Instructions ast_to_ita_instructions(Symbol_Table<> const& symbols,
    util::AST_Node const& node,
    util::AST_Node const& details,
    int* temporary_index,
    int* identifier_index,
    bool statement = false);

} // namespace credence::ir
