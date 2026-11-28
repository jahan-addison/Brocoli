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

#include <credence/language/hir/hir.h> // for Data_Kind
#include <credence/util.h>             // for AST_Node
#include <easyjson.h>                  // for JSON
#include <iosfwd>                      // for ostream
#include <string>                      // for string

/****************************************************************************
 * Tree Printer
 *
 * Prints the AST and the HIR as trees, one node per line, with each child
 * under its parent. The HIR also prints on one line, in the form of the
 * examples in hir.h.
 *
 *  Example:
 *
 *    main() {
 *      auto x;
 *      x = 5 + 3 * 2;
 *    }
 *
 *  Becomes, as the HIR of the assignment:
 *
 *    symbol
 *    ├── lvalue x
 *    └── relation +
 *        ├── literal 5:int:4
 *        └── relation *
 *            ├── literal 3:int:4
 *            └── literal 2:int:4
 *
 *  And on one line:
 *
 *    Symbol(LValue(x), Relation(+, Literal(5:int:4), Relation(*, ...)))
 *
 ****************************************************************************/

namespace credence::language {

/**
 * @brief Check if a value of the AST is a node, an object with a `node` key
 */
constexpr bool is_ast_node(util::AST_Node const& value)
{
    return value.JSON_type() == util::AST_Node::Class::Object and
           value.has_key("node");
}

/**
 * @brief Print an AST node and its children as a tree
 */
void print_ast(std::ostream& os, util::AST_Node const& node);

/**
 * @brief Print an HIR expression and its children as a tree
 */
void print_hir(std::ostream& os, hir::Data_Kind::Kind const& kind);

/**
 * @brief Get an HIR expression on one line, `Symbol(LValue(x), ...)`
 */
std::string hir_to_string(hir::Data_Kind::Kind const& kind);

} // namespace credence::language
