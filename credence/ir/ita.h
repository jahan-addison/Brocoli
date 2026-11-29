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

#include <credence/ir/context.h>     // for ITA_Context
#include <credence/ir/instruction.h> // for Instructions, Quadruple, emit_to
#include <credence/ir/statement.h>   // for Statement_Builder
#include <credence/symbol.h>         // for Symbol_Table
#include <credence/util.h> // for AST_Node, CREDENCE_PRIVATE_UNLESS_TESTED
#include <cstddef>         // for size_t
#include <ostream>         // for ostream
#include <string>          // for basic_string, string
#include <string_view>     // for string_view
#include <utility>         // for pair
#include <vector>          // for vector

/****************************************************************************
 * Instruction Tuple Abstraction
 *
 * The intermediate representation (IR) is formalized as a linear four-tuple,
 * named the Instruction Tuple Abstraction (ITA). The ITA comprises a collection
 * of platform-independent instructions that approximate the structure and
 * semantics of a target machine language.
 *
 * See ir/readme.md for details.
 *
 *  Example transformation:
 *
 *  main() {
 *    auto x;
 *    x = 5 + 10;
 *  }
 *
 *  Becomes:
 *
 *  __main():
 *   BeginFunc ;
 *    LOCL x;
 *    _t2 = (5:int:4) + (10:int:4);
 *    x = _t2;
 *  _L1:
 *    LEAVE;
 *   EndFunc ;
 *
 ****************************************************************************/

namespace credence::ir {

/**
 * @brief Instruction Tuple Abstraction of a program's definitions, with a
 * statement builder for each function body
 */
class ITA : public detail::ITA_Context
{
  public:
    using Node = util::AST_Node;
    using Instruction_Pair = std::pair<Symbol_Table<>, Instructions>;

  public:
    explicit ITA() = default;
    explicit ITA(Node const& internal_symbols)
        : ITA_Context(internal_symbols)
    {
    }

    // the statement builder refers to this object
    ITA(ITA const&) = delete;
    ITA& operator=(ITA const&) = delete;
    ITA(ITA&&) = delete;
    ITA& operator=(ITA&&) = delete;
    ~ITA() = default;

  public:
    /**
     * @brief Get the statement builder
     */
    Statement_Builder& statements() { return statements_; }

  public:
    /**
     * @brief Emit the instructions to a std::ostream, tab-indented if set
     */
    inline void emit(std::ostream& os, bool indent = false)
    { // not constexpr until C++23
        for (auto const& i : instructions_)
            detail::emit_to(os, i, indent);
    }

  public:
    /**
     * @brief Instructions factory methods
     */
    static inline Instructions make_ita_instructions(
        ITA::Node const& internal_symbols,
        ITA::Node const& node)
    {
        auto ita = ITA{ internal_symbols };
        return ita.build_from_definitions(node);
    }
    static inline Instruction_Pair make_ita_instructions_with_globals(
        ITA::Node const& internal_symbols,
        ITA::Node const& node)
    {
        auto ita = ITA{ internal_symbols };
        return std::pair<Symbol_Table<>&, Instructions>(
            ita.globals_, ita.build_from_definitions(node));
    }

  public:
    Instructions build_from_definitions(Node const& node);

  private:
    using Parameters = std::vector<std::string>;

    // clang-format off
  CREDENCE_PRIVATE_UNLESS_TESTED:
    Instructions build_from_function_definition(Node const& node);
    void build_from_vector_definition(Node const& node);
    void build_from_union_definition(Node const& node);
    void build_from_global_vector(std::string const& name,
        std::size_t size,
        Node const& values);
    constexpr std::string build_function_label_from_parameters(
        std::string_view name,
        Parameters const& parameters);
    // clang-format on

  private:
    Instructions instructions_;
    Statement_Builder statements_{ *this };
};

inline ITA::Instruction_Pair make_ita_instructions(
    util::AST_Node const& internals_symbols,
    util::AST_Node const& definitions)
{
    return ITA::make_ita_instructions_with_globals(
        internals_symbols, definitions);
}

} // namespace credence::ir
