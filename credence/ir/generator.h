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

#include <credence/ir/instruction.h>        // for emit
#include <credence/ir/ita.h>                // for ITA
#include <credence/ir/visitor.h>            // for Frame_Visitor
#include <credence/language/hir/analyzer.h> // for Analyzer, Object_Table_PTR
#include <credence/util.h>                  // for AST_Node
#include <ostream>                          // for ostream

/****************************************************************************
 * IR Generator
 *
 * Generates the IR of a program: semantic analysis builds the object table,
 * the ITA constructs the instructions, and the frame visitor records each
 * function's frame in the table. The backends generate code from the result.
 *
 *  Example:
 *
 *    auto program = ir::make_program(symbols, ast);
 *
 *  Becomes:
 *
 *    program.objects        // the object table
 *    program.instructions   // the ITA instructions
 *
 ****************************************************************************/

namespace credence::ir {

/**
 * @brief Object table and IR instructions of a compiled program
 */
struct Program
{
    Object_Table_PTR objects{};
    Instructions_PTR instructions{};
};

/**
 * @brief Create the IR of a program from its symbols and definitions
 */
inline Program make_program(util::AST_Node const& symbols,
    util::AST_Node const& ast)
{
    auto objects = language::hir::Analyzer::build(symbols, ast);
    auto instructions = ITA::make_ita_instructions(symbols, ast);
    auto frames = Frame_Visitor{ objects, instructions };
    frames.visit();
    return { frames.get_objects(), frames.get_instructions() };
}

/**
 * @brief Emit the IR instructions of a program
 */
inline void emit(std::ostream& os,
    util::AST_Node const& symbols,
    util::AST_Node const& ast)
{
    detail::emit(os, *make_program(symbols, ast).instructions);
}

} // namespace credence::ir
