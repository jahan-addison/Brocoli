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
#include <credence/map.h>            // for Ordered_Map
#include <credence/symbol.h>         // for Symbol_Table
#include <credence/util.h>           // for AST_Node
#include <easyjson.h>                // for JSON
#include <source_location>           // for source_location
#include <string_view>               // for string_view

/****************************************************************************
 * ITA Context
 *
 * State shared by the ITA and its statement builder: the hoisted symbols,
 * the symbols of the current function, the globals, the unions, the
 * temporary counter, and the branch state.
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
class ITA_Context
{
  public:
    using Node = util::AST_Node;

  public:
    explicit ITA_Context()
        : internal_symbols_(empty_symbols())
    {
    }
    explicit ITA_Context(Node const& internal_symbols)
        : internal_symbols_(internal_symbols)
    {
    }

    ITA_Context(ITA_Context const&) = delete;
    ITA_Context& operator=(ITA_Context const&) = delete;
    ITA_Context(ITA_Context&&) = delete;
    ITA_Context& operator=(ITA_Context&&) = delete;
    ~ITA_Context() = default;

  public:
    /**
     * @brief Create a label, `_L5`, from the temporary counter
     */
    constexpr Quadruple make_temporary()
    {
        return ir::make_temporary(&temporary);
    }

    /**
     * @brief Reset the temporary counter and create the root branch, `_L1`
     */
    constexpr void make_root_branch()
    {
        temporary = 0;
        branch.set_root_branch(&temporary);
    }

    /**
     * @brief Get an empty node for a context with no hoisted symbols
     */
    static Node const& empty_symbols()
    {
        static Node const symbols{};
        return symbols;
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
    Node const& internal_symbols_;
    Symbol_Table<> symbols_{};
    Symbol_Table<> globals_{};
    int temporary{ 0 };
    int identifier{ 0 };
    Branch branch{ &temporary };

    Ordered_Map<std::string, Symbol_Table<>> unions_{};
};

} // namespace credence::ir::detail
