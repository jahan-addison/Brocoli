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

#include <credence/ir/inserter.h>           // for Assignment_Inserter
#include <credence/ir/instruction.h>        // for Quadruple, Instructions
#include <credence/ir/visitor.h>            // for IR_Visitor
#include <credence/language/hir/analyzer.h> // for Object_Table_PTR
#include <credence/map.h>                   // for Ordered_Map
#include <credence/object/table.h>          // for Object_Table, Function, Stack
#include <credence/symbol.h>                // for Symbol_Table
#include <credence/types.h>                 // for Label, Address
#include <credence/util.h> // for AST_Node, CREDENCE_PRIVATE_UNLESS_TESTED
#include <memory>          // for shared_ptr, make_shared
#include <utility>         // for move

/****************************************************************************
 * IR Frame Visitor
 *
 * Visits the ITA instructions of a program and records each function's
 * frame in the object table built by semantic analysis - its labels,
 * locals, globals, call arguments, and return value. Each assignment is
 * passed to the assignment inserter.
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
 *  Becomes:
 *
 *    functions["add"] -> { labels: {_L1}, ret: (_t2, x + y) }
 *
 ****************************************************************************/

namespace credence::ir {

using Instructions_PTR = std::shared_ptr<Instructions>;

/**
 * @brief IR visitor of each function's frame, with an assignment inserter
 */
class Frame_Visitor : public IR_Visitor
{
  public:
    using Address_Table = Symbol_Table<Label, type::semantic::Address>;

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
    // the address of each function and its labels
    Address_Table address_table{};
    Ordered_Map<Label, Address_Table> label_addresses{};
    // clang-format on
};

bool stack_frame_contains_call_instruction(object::Function const& frame,
    Instructions const& instructions);

} // namespace credence::ir
