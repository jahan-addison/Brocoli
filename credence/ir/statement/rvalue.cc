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

#include <credence/ir/statement/statement.h>

#include <credence/error.h>                  // for credence_assert_equal
#include <credence/ir/temporary/temporary.h> // for ast_to_ita_instructions
#include <easyjson.h>                        // for JSON

namespace credence::ir::statement {

/**
 * @brief Construct a set of ita instructions from an rvalue statement
 */
Instructions build_from_rvalue_statement(Context& context, Node const& node)
{
    credence_assert_equal(node["node"].to_string(), "statement");
    credence_assert_equal(node["root"].to_string(), "rvalue");
    credence_assert(node.has_key("left"));
    auto statement = node["left"];
    return ast_to_ita_instructions(context.symbols_,
        statement,
        context.internal_symbols_,
        &context.temporary,
        &context.identifier,
        true)
        .first;
}

} // namespace credence::ir::statement
