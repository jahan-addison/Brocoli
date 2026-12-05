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

#include <credence/ir/context.h>             // for ITA_Context
#include <credence/ir/instruction.h>         // for Instructions
#include <credence/ir/statement/statement.h> // for build_from_block_statement
#include <credence/util.h>                   // for AST_Node
#include <cstddef>                           // for size_t
#include <string>                            // for basic_string, string
#include <string_view>                       // for string_view
#include <vector>                            // for vector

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

using ITA_Context = detail::ITA_Context;

/**
 * @brief Build the function label from a parameter pack
 *  Example:
 *     __main(argc,argv):
 */
constexpr std::string build_function_label_from_parameters(
    std::string_view name,
    std::vector<std::string> const& parameters)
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

Instructions build_from_definitions(ITA_Context& context,
    util::AST_Node const& node);
Instructions build_from_function_definition(ITA_Context& context,
    util::AST_Node const& node);
void build_from_vector_definition(ITA_Context& context,
    util::AST_Node const& node);
void build_from_union_definition(ITA_Context& context,
    util::AST_Node const& node);
void build_from_global_vector(ITA_Context& context,
    std::string const& name,
    std::size_t size,
    util::AST_Node const& values);

/**
 * @brief Create the ITA instructions of a program from its symbols and
 * definitions
 */
inline Instructions make_ita_instructions(
    util::AST_Node const& internal_symbols,
    util::AST_Node const& node)
{
    auto context = ITA_Context{ internal_symbols };
    return build_from_definitions(context, node);
}

} // namespace credence::ir
