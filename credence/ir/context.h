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

#include <credence/error.h>          // for credence_compile_error
#include <credence/ir/branch.h>      // for Branch
#include <credence/ir/instruction.h> // for Quadruple, make_temporary
#include <credence/symbol.h>         // for Symbol_Table
#include <credence/util.h>           // for AST_Node
#include <easyjson.h>                // for JSON
#include <source_location>           // for source_location
#include <string_view>               // for string_view

/****************************************************************************
 * ITA Context
 *
 * The state the ITA and its statement builder share while they translate a
 * program - the hoisted symbols of the program, the symbols of the function
 * under translation, the globals, the temporary and identifier counters,
 * and the branch state.
 *
 *  Example:
 *
 *    main() {
 *      auto x;
 *      extrn unit;
 *    }
 *
 *  Becomes:
 *
 *    symbols_    // x, and unit from the globals
 *    globals_    // unit
 *
 ****************************************************************************/

namespace credence::ir::detail {

/**
 * @brief State shared by the ITA and its statement builder
 */
class Context
{
  public:
    using Node = util::AST_Node;

  public:
    explicit Context() = default;
    explicit Context(Node const& internal_symbols)
        : internal_symbols_(internal_symbols)
    {
    }

    // the branch state refers to the temporary counter of this object, so a
    // copy or move would refer to its source's
    Context(Context const&) = delete;
    Context& operator=(Context const&) = delete;
    Context(Context&&) = delete;
    Context& operator=(Context&&) = delete;
    ~Context() = default;

  public:
    /**
     * @brief Create a label, `_L5`, from the temporary counter
     */
    constexpr Quadruple make_temporary()
    {
        return ir::make_temporary(&temporary);
    }

    /**
     * @brief Reset the temporary counter and create the root branch of a
     * function, `_L1`
     */
    constexpr void make_root_branch()
    {
        temporary = 0;
        branch.set_root_branch(&temporary);
    }

    /**
     * @brief Raise an ITA construction error on a symbol
     */
    [[noreturn]] void ita_error(std::string_view message,
        std::string_view symbol,
        std::source_location const& location =
            std::source_location::current()) const
    {
        credence_compile_error(location, message, symbol, internal_symbols_);
    }

  public:
    util::AST_Node internal_symbols_;
    Symbol_Table<> symbols_{};
    Symbol_Table<> globals_{};
    int temporary{ 0 };
    int identifier{ 0 };
    Branch branch{ &temporary };
};

} // namespace credence::ir::detail
