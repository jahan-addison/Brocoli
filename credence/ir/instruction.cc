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

#include <credence/ir/instruction.h>

#include <algorithm>        // for unique
#include <credence/types.h> // for get_unary_operator, is_unary_expression
#include <credence/util.h>  // for range_contains
#include <initializer_list> // for initializer_list
#include <matchit.h>        // for pattern, PatternHelper, match
#include <ostream>          // for ostream
#include <string>           // for basic_string, string
#include <utility>          // for pair

namespace credence {

namespace ir {

namespace m = matchit;

std::pair<std::string, std::string> get_rvalue_from_mov_quadruple(
    Quadruple const& instruction)
{
    std::string rvalue{};
    std::string unary{};

    auto r2 = std::get<2>(instruction);
    auto r3 = std::get<3>(instruction);

    if (type::is_unary_expression(r2))
        unary = type::get_unary_operator(r2);
    if (!r2.empty())
        rvalue += r2;

    if (type::is_unary_expression(r3))
        unary = type::get_unary_operator(r3);
    if (!r3.empty())
        rvalue += r3;

    return { rvalue, unary };
}

/**
 * @brief Emit a single quadrupl-tuple to a std::ostream
 *   If indent is true indent with a tab for formatting
 */
void detail::emit_to(std::ostream& os, Quadruple const& ita, bool indent)
{ // not constexpr until C++23
    Instruction op = std::get<Instruction>(ita);
    const std::initializer_list<Instruction> lhs_instruction = {
        Instruction::GOTO,
        Instruction::GLOBL,
        Instruction::LOCL,
        Instruction::PUSH,
        Instruction::LABEL,
        Instruction::POP,
        Instruction::CALL
    };
    // clang-format on
    if (util::range_contains(op, lhs_instruction)) {
        if (op == Instruction::LABEL) {
            os << std::get<1>(ita) << ":" << '\n';
        } else {
            if (indent)
                os << "    ";
            if (not std::get<2>(ita).empty())
                os << op << " " << std::get<1>(ita) << " " << std::get<2>(ita)
                   << ";" << '\n';
            else
                os << op << " " << std::get<1>(ita) << ";" << '\n';
        }
    } else {
        if (indent) {
            if (op != Instruction::FUNC_START and op != Instruction::FUNC_END)
                os << "    ";
        }
        m::match(op)(
            m::pattern | Instruction::RETURN =
                [&] { os << op << " " << std::get<1>(ita) << ";" << '\n'; },
            m::pattern | Instruction::LEAVE = [&] { os << op << ";" << '\n'; },
            m::pattern | m::or_(Instruction::IF, Instruction::JMP_E) =
                [&] {
                    os << op << " " << std::get<1>(ita) << " "
                       << std::get<2>(ita) << " " << std::get<3>(ita) << ";"
                       << '\n';
                },
            m::pattern | m::_ =
                [&] {
                    os << std::get<1>(ita) << " " << op << " "
                       << std::get<2>(ita) << std::get<3>(ita) << ";" << '\n';
                    if (indent and op == Instruction::FUNC_END)
                        os << "\n\n";
                }

        );
    }
}

/**
 * @brief Erase each GOTO instruction that directly follows another GOTO
 *
 * No label separates the two jumps, so nothing can reach the second
 */
void detail::erase_unreachable_goto_instructions(Instructions& instructions)
{
    auto unreachable = std::ranges::unique(
        instructions, [](Quadruple const& last, Quadruple const& next) {
            return std::get<Instruction>(last) == Instruction::GOTO and
                   std::get<Instruction>(next) == Instruction::GOTO;
        });
    instructions.erase(unreachable.begin(), unreachable.end());
}

} // namespace ir

} // namespace credence
