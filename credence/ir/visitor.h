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

#include <credence/ir/inserter.h>    // for Assignment_Inserter
#include <credence/ir/instruction.h> // for Instruction, Quadruple, Instructions
#include <credence/language/hir/analyzer.h> // for Object_Table_PTR
#include <credence/object/table.h>          // for Object_Table, Function, Stack
#include <credence/symbol.h>                // for Symbol_Table
#include <credence/types.h>                 // for Label, Address
#include <credence/util.h> // for AST_Node, CREDENCE_PROTECTED_UNLESS_TESTED
#include <memory>          // for shared_ptr, make_shared
#include <tuple>           // for get
#include <utility>         // for move

/****************************************************************************
 * IR Visitor
 *
 * Visits each instruction of the ITA in order, with a hook for each kind of
 * instruction that does nothing unless a visitor overrides it. The frame
 * visitor records each function's frame in the object table built by
 * semantic analysis, and passes each assignment to the assignment inserter.
 *
 *  Example:
 *
 *    __add(x,y):
 *     BeginFunc ;
 *      _t2 = x + y;
 *      RET _t2;
 *    _L1:
 *      LEAVE;
 *     EndFunc ;
 *
 *  Becomes, as the hooks of the frame visitor:
 *
 *    from_label_ita        // __add(x,y):
 *    from_func_start_ita   // functions["add"]
 *    from_mov_ita          // _t2 = x + y, by the assignment inserter
 *    from_return_ita       // ret: (_t2, x + y)
 *    from_label_ita        // labels: {_L1}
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
            before_instruction();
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
            after_instruction();
        }
    }

  public:
    /**
     * @brief Hooks around each instruction, called before and after its own
     * hook with instruction_index set
     */
    virtual void before_instruction() {}
    virtual void after_instruction() {}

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

using Instructions_PTR = std::shared_ptr<Instructions>;

/**
 * @brief IR visitor of each function's frame, with an assignment inserter
 */
class Frame_Visitor : public IR_Visitor
{
  public:
    Frame_Visitor() = delete;
    ~Frame_Visitor() override = default;

#ifdef CREDENCE_TEST
    explicit Frame_Visitor(util::AST_Node const& hoisted_symbols)
        : objects_(std::make_shared<object::Object_Table>())
        , instructions_(std::make_shared<Instructions>())
        , inserter_(objects_)
    {
        objects_->hoisted_symbols() = hoisted_symbols;
        objects_->globals() = Symbol_Table<>{};
    }
#endif
    explicit Frame_Visitor(Object_Table_PTR objects, Instructions& instructions)
        : objects_(std::move(objects))
        , instructions_(std::make_shared<Instructions>(std::move(instructions)))
        , inserter_(objects_)
    {
    }

  public:
    using IR_Visitor::visit;

    /**
     * @brief Visit each instruction of the program
     */
    inline void visit() { visit(*instructions_); }

    /**
     * @brief Get the assignment inserter
     */
    Assignment_Inserter& inserter() { return inserter_; }

  public:
    Object_Table_PTR& get_objects() { return objects_; }
    Instructions_PTR& get_instructions() { return instructions_; }
    constexpr bool is_stack_frame() const { return inserter_.is_stack_frame(); }
    object::Function& get_stack_frame() { return inserter_.get_stack_frame(); }

  public:
    void from_func_start_ita(Label const& label) override;
    void from_func_end_ita(Quadruple const& instruction) override;
    void from_label_ita(Quadruple const& instruction) override;
    void from_locl_ita(Quadruple const& instruction) override;
    void from_globl_ita(Quadruple const& instruction) override;
    void from_push_ita(Quadruple const& instruction) override;
    void from_pop_ita(Quadruple const& instruction) override;
    void from_return_ita(Quadruple const& instruction) override;
    void from_mov_ita(Quadruple const& instruction) override
    {
        inserter_.insert(instruction);
    }

    // clang-format off
  CREDENCE_PRIVATE_UNLESS_TESTED:
    Object_Table_PTR objects_;
    Instructions_PTR instructions_;
    Assignment_Inserter inserter_;
    // the arguments of the next call, pushed by PUSH
    object::Stack stack{};
    // clang-format on
};

bool stack_frame_contains_call_instruction(object::Function const& frame,
    Instructions const& instructions);

} // namespace credence::ir
