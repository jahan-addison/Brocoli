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

#include <credence/util.h> // for to_constexpr_string, range_contains
#include <cstdint>         // for uint8_t
#include <deque>           // for deque
#include <iomanip>         // for setw
#include <sstream>         // for basic_ostream, ostringstream
#include <string>          // for basic_string, string
#include <tuple>           // for tuple, get, make_tuple
#include <utility>         // for pair

/****************************************************************************
 * ITA Instructions
 *
 * The instruction set of the ITA, a quadruple of an instruction and up to
 * three operands, with the temporaries and labels the ITA creates and the
 * printers of an instruction.
 *
 *  Example:
 *
 *    make_quadruple(Instruction::MOV, "x", "(5:int:4)")
 *    make_temporary(&temporary, "x + y")
 *
 *  Becomes:
 *
 *    x = (5:int:4);
 *    _t1 = x + y;
 *
 ****************************************************************************/

namespace credence {

namespace ir {

enum class Instruction : std::uint8_t
{
    FUNC_START,
    FUNC_END,
    LABEL,
    GOTO,
    LOCL,
    GLOBL,
    IF,
    JMP_E,
    PUSH,
    POP,
    CALL,
    CMP,
    MOV,
    RETURN,
    LEAVE,
    NOOP
};

using Quadruple =
    std::tuple<Instruction, std::string, std::string, std::string>;
using Instructions = std::deque<Quadruple>;

/**
 * @brief Create a qaudruple-tuple from 4 operands, 3 optional
 */
constexpr Quadruple make_quadruple(Instruction op,
    std::string const& s1 = "",
    std::string const& s2 = "",
    std::string const& s3 = "")
{
    return std::make_tuple(op, s1, s2, s3);
}

/**
 * @brief Insert instructions from one std::deque into another
 */
inline void insert(Instructions& to, Instructions const& from)
{
    to.insert(to.end(), from.begin(), from.end());
}

/**
 * @brief Create a temporary (e.g. _t5) lvalue from the current temporary
 * size Set as a Instruction::MOV instruction with the right-hamd-side
 */
constexpr inline Quadruple make_temporary(int* temporary_size,
    std::string const& temp)
{
    return make_quadruple(Instruction::MOV,
        std::string{ "_t" } +
            util::to_constexpr_string<int>(++(*temporary_size)),
        temp);
}

/**
 * @brief Create a temporary (e.g. _t5) lvalue from the current temporary
 * size Set as a standlone Instruction::LABEL instruction
 */
constexpr inline Quadruple make_temporary(int* temporary_size)
{
    return make_quadruple(Instruction::LABEL,
        std::string{ "_L" } +
            util::to_constexpr_string<int>(++(*temporary_size)),
        "");
}

namespace detail {

constexpr std::ostream& operator<<(std::ostream& os, Instruction const& op)
{
    switch (op) {
        case Instruction::FUNC_START:
            os << "BeginFunc";
            break;
        case Instruction::FUNC_END:
            os << "EndFunc";
            break;
        case Instruction::LABEL:
            break;
        case Instruction::MOV:
            os << "=";
            break;
        case Instruction::NOOP:
            os << "";
            break;
        case Instruction::CMP:
            os << "CMP";
            break;
        case Instruction::RETURN:
            os << "RET";
            break;
        case Instruction::GLOBL:
            os << "GLOBL";
            break;
        case Instruction::LOCL:
            os << "LOCL";
            break;
        case Instruction::LEAVE:
            os << "LEAVE";
            break;
        case Instruction::JMP_E:
            os << "JMP_E";
            break;
        case Instruction::IF:
            os << "IF";
            break;
        case Instruction::PUSH:
            os << "PUSH";
            break;
        case Instruction::POP:
            os << "POP";
            break;
        case Instruction::CALL:
            os << "CALL";
            break;
        case Instruction::GOTO:
            os << "GOTO";
            break;
        default:
            os << "null";
            break;
    }
    return os;
}

/**
 * @brief Use operator<< to implement instruction symbol to string
 */
inline std::string instruction_to_string(
    Instruction op) // not constexpr until C++23
{
    std::ostringstream os;
    os << op;
    return os.str();
}

/**
 * @brief Use std::ostringstream to implement qaudruple-tuple to string
 */
inline std::string quadruple_to_string(
    Quadruple const& ita) // not constexpr until C++23
{
    std::ostringstream os;
    os << std::setw(2) << std::get<1>(ita) << std::get<0>(ita)
       << std::get<2>(ita) << std::get<3>(ita);

    return os.str();
}

void emit_to(std::ostream& os, Quadruple const& ita, bool indent = false);

void erase_unreachable_goto_instructions(Instructions& instructions);

/**
 * @brief Emit a std::deque of instructions to a std::ostream
 *   If indent is true indent with a tab for formatting
 */
inline void emit(std::ostream& os,
    Instructions const& instructions,
    bool indent = true) // not constexpr until C++23
{
    for (auto i = instructions.begin(); i < instructions.end(); i++) {
        if (i == instructions.end() - 1 and indent) {
            emit_to(os, *i, false);
            os << '\n';
        } else
            emit_to(os, *i, indent);
    }
}

} // namespace detail

std::pair<std::string, std::string> get_rvalue_from_mov_qaudruple(
    Quadruple const& instruction);

/**
 * @brief Get the lvalue from an ita MOV instruction
 */
constexpr std::string get_lvalue_from_mov_qaudruple(
    Quadruple const& instruction)
{
    return std::get<1>(instruction);
}

} // namespace ir

} // namespace credence
