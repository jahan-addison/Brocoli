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

#include <credence/ir/instruction.h> // for Instruction, Quadruple, Instructions
#include <credence/types.h>          // for Address, Label
#include <credence/util.h>           // for CREDENCE_PROTECTED_UNLESS_TESTED
#include <tuple>                     // for get

/****************************************************************************
 * IR Visitor
 *
 * Visits each instruction of the ITA in order, with a hook for each kind of
 * instruction. A hook does nothing unless a visitor overrides it, so a pass
 * over the IR overrides only the instructions it reads.
 *
 *  Example:
 *
 *    __main():
 *     BeginFunc ;
 *      LOCL x;
 *      x = (5:int:4);
 *      LEAVE;
 *     EndFunc ;
 *
 *  Becomes, as the hooks a visitor is called with:
 *
 *    from_label_ita        // __main():
 *    from_func_start_ita   // __main()
 *    from_locl_ita         // x
 *    from_mov_ita          // x = (5:int:4)
 *    from_leave_ita
 *    from_func_end_ita
 *
 ****************************************************************************/

namespace credence::ir {

/**
 * @brief Visitor of each ITA instruction kind
 */
class IR_Visitor
{
  public:
    using Label = type::semantic::Label;
    using Address = type::semantic::Address;

  public:
    IR_Visitor() = default;
    IR_Visitor(IR_Visitor const&) = default;
    IR_Visitor& operator=(IR_Visitor const&) = default;
    IR_Visitor(IR_Visitor&&) = default;
    IR_Visitor& operator=(IR_Visitor&&) = default;
    virtual ~IR_Visitor() = default;

  public:
    /**
     * @brief Visit each instruction in order
     *
     * A `BeginFunc` takes the label of the function from the instruction
     * before it, and the index of the instruction under visit is
     * instruction_index
     */
    inline void visit(Instructions const& instructions)
    {
        for (instruction_index = 0; instruction_index < instructions.size();
            instruction_index++) {
            auto const& instruction = instructions[instruction_index];
            switch (std::get<Instruction>(instruction)) {
                case Instruction::FUNC_START:
                    from_func_start_ita(
                        std::get<1>(instructions[instruction_index - 1]));
                    break;
                case Instruction::FUNC_END:
                    from_func_end_ita(instruction);
                    break;
                case Instruction::LABEL:
                    from_label_ita(instruction);
                    break;
                case Instruction::GOTO:
                    from_goto_ita(instruction);
                    break;
                case Instruction::LOCL:
                    from_locl_ita(instruction);
                    break;
                case Instruction::GLOBL:
                    from_globl_ita(instruction);
                    break;
                case Instruction::IF:
                    from_if_ita(instruction);
                    break;
                case Instruction::JMP_E:
                    from_jmp_e_ita(instruction);
                    break;
                case Instruction::PUSH:
                    from_push_ita(instruction);
                    break;
                case Instruction::POP:
                    from_pop_ita(instruction);
                    break;
                case Instruction::CALL:
                    from_call_ita(instruction);
                    break;
                case Instruction::CMP:
                    from_cmp_ita(instruction);
                    break;
                case Instruction::MOV:
                    from_mov_ita(instruction);
                    break;
                case Instruction::RETURN:
                    from_return_ita(instruction);
                    break;
                case Instruction::LEAVE:
                    from_leave_ita(instruction);
                    break;
                case Instruction::NOOP:
                    break;
            }
        }
    }

  public:
    virtual void from_func_start_ita(Label const&) {}
    virtual void from_func_end_ita(Quadruple const&) {}
    virtual void from_label_ita(Quadruple const&) {}
    virtual void from_goto_ita(Quadruple const&) {}
    virtual void from_locl_ita(Quadruple const&) {}
    virtual void from_globl_ita(Quadruple const&) {}
    virtual void from_if_ita(Quadruple const&) {}
    virtual void from_jmp_e_ita(Quadruple const&) {}
    virtual void from_push_ita(Quadruple const&) {}
    virtual void from_pop_ita(Quadruple const&) {}
    virtual void from_call_ita(Quadruple const&) {}
    virtual void from_cmp_ita(Quadruple const&) {}
    virtual void from_mov_ita(Quadruple const&) {}
    virtual void from_return_ita(Quadruple const&) {}
    virtual void from_leave_ita(Quadruple const&) {}

    // clang-format off
  CREDENCE_PROTECTED_UNLESS_TESTED:
    Address instruction_index{ 0 };
    // clang-format on
};

} // namespace credence::ir
