# Intermediate Representation

The intermediate representation (IR) is formalized as a linear four-tuple, named the Instruction Tuple Abstraction (ITA). The ITA comprises a collection of platform-independent instructions that approximate the structure and semantics of a target machine language.

The `ITA` in [`ita.cc`](/credence/ir/ita.cc) translates the program's definitions, and its `Statement_Builder` in [`statement.cc`](/credence/ir/statement.cc) walks each function body statement by statement. For a statement holding an expression, `ast_to_ita_instructions` in [`temporary.cc`](/credence/ir/temporary.h) gets a queue back from `AST_Lowering` and `Shunting_Yard` (see [the language frontend](/credence/language/README.md) for that part), its rvalues in reverse polish form. From there it's constructed by two stacks, an operand stack and a temporary stack: the operand stack is derived from that queue, and the temporary stack serves to decouple operands, enabling data types to be encoded within a three- or four-tuple framework. The detailed algorithm for temporary stack construction is provided [here](https://github.com/jahan-addison/Brocoli/blob/d9eb0ce3dafc5606a32eff7cf457e3ed985ea650/credence/ir/temporary.h#L68).

## Files

* [`instruction.h`](/credence/ir/instruction.h) - the instruction set, quadruples, temporaries, and labels
* [`branch.h`](/credence/ir/branch.h) - the branch state, the label stack of each `if`, `while`, and `case`
* [`context.h`](/credence/ir/context.h) - the state the ITA and its statement builder share
* [`statement.h`](/credence/ir/statement.h) - the `Statement_Builder`, the statements of a function body
* [`ita.h`](/credence/ir/ita.h) - the `ITA`, the definitions of a program and each function
* [`temporary.h`](/credence/ir/temporary.h) - the expressions, from queue to quadruples
* [`visitor.h`](/credence/ir/visitor.h) - the `IR_Visitor`, a hook for each instruction
* [`frame.h`](/credence/ir/frame.h) - the `Frame_Visitor`, each function's frame in the object table
* [`inserter.h`](/credence/ir/inserter.h) - the `Assignment_Inserter`, the typed value of each assignment
* [`generator.h`](/credence/ir/generator.h) - `make_program`, a program's object table and instructions

## Instructions

The instruction set:

```C++
    enum class Instruction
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
```

## Labels

#### _L{integer}

Local scoped labels:

* **Note**: `_L1` is reserved for the root function scope

```asm
_L2:
    _t5 = x > y;
    IF _t5 GOTO _L4;
_L3:
    x = (0:int:4);
_L1:
    LEAVE;
_L4:
    x = x - 1;
    GOTO _L2;
```


#### __{string}

Symbolic labels that are global scope and added in the symbol table:

* **Note** `__main` is the reserved main function

```asm
__main():
 BeginFunc ;
    x = (5:int:4);
    y = (1:int:4);
    LEAVE;
 EndFunc ;
```

## Branching

A block is built as two lists of instructions - the inline path, and the bodies of its `if`, `while`, and `case` statements, deferred. The jump of a branching statement stays inline, and its body is placed after the function's `LEAVE`, so each body ends with a `GOTO` back to the label the inline path resumes at. The labels are a stack in [`branch.h`](/credence/ir/branch.h), pushed before a branching statement and popped after it.

```asm
_L2:
    _t5 = x > (1:int:4);
    IF _t5 GOTO _L4;
_L3:
_L1:
    LEAVE;
_L4:
    x = (1:int:4);
    GOTO _L3;
```


## Frame Visitor

The `Frame_Visitor` visits the IR and records each function's frame in the [object table](/credence/object/README.md) built by [semantic analysis](/credence/language/README.md#semantic-analysis) - its labels, locals, call arguments, return value, and the addresses of functions and labels. Its `Assignment_Inserter` inserts the typed value of each assignment, to a local, a temporary, a pointer, or a vector element. Type checking and out-of-range boundary checks are done before the IR is constructed, so neither raises compile errors of its own. Each string, float, and double literal is recorded for the data section, including the operands of a binary expression and the value of a `RET`. The result provides a base for generating type- and size-safe platform-specific machine code.

A `GOTO` directly after another `GOTO` is unreachable, and the ITA drops it when it constructs a function. A `RET` jumps to the end of its function, unless it's the last statement of the function body.


## Example:

Brocoli Code:

```C
main() {
    auto* a;
    auto c, i, j;
    extrn unit;
    c = unit;
    a = &c;
    i = 1;
    j = add(c, sub(c, i)) - 2;
    if (c > i) {
        while (j > i) {
            j--;
        }
    }
    c = 0;
}

str(i) {
    extrn mess;
    return (mess[i]);
}

add(x,y) {
    return (x + y);
}

sub(x,y) {
    return (x - y);
}

unit 10;

mess [3] "too bad", "tough luck", "that's the breaks";

```

ITA:


```asm
__main():
 BeginFunc ;
    LOCL *a;
    LOCL c;
    LOCL i;
    LOCL j;
    GLOBL unit;
    c = unit;
    _t6 = & c;
    a = _t6;
    i = (1:int:4);
    _p2_1 = c;
    _p4_3 = c;
    _p5_4 = i;
    PUSH _p5_4;
    PUSH _p4_3;
    CALL sub;
    POP 16;
    _t7 = RET;
    _p3_2 = _t7;
    PUSH _p3_2;
    PUSH _p2_1;
    CALL add;
    POP 16;
    _t8 = RET;
    _t9 = _t8;
    j = _t9 - (2:int:4);
_L10:
    _t13 = c > i;
    IF _t13 GOTO _L12;
_L11:
    c = (0:int:4);
_L1:
    LEAVE;
_L12:
_L14:
_L16:
    _t17 = j > i;
    IF _t17 GOTO _L15;
    GOTO _L11;
_L15:
    j = --j;
    GOTO _L14;
 EndFunc ;


__str(i):
 BeginFunc ;
    GLOBL mess;
    RET mess[i] ;
_L1:
    LEAVE;
 EndFunc ;


__add(x,y):
 BeginFunc ;
    _t2 = x + y;
    RET _t2;
_L1:
    LEAVE;
 EndFunc ;


__sub(x,y):
 BeginFunc ;
    _t2 = x - y;
    RET _t2;
_L1:
    LEAVE;
 EndFunc ;
```