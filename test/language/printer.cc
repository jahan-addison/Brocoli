#include <doctest/doctest.h> // for ResultBuilder, CHECK, TestCase, TEST_CASE

#include <credence/language/hir/hir.h>   // for Data_Kind, make_lvalue
#include <credence/language/literal.h>   // for Literal
#include <credence/language/operators.h> // for Operator
#include <credence/language/printer.h>   // for print_ast, print_hir, hir_to...
#include <credence/util.h>               // for AST_Node, AST
#include <easyjson.h>                    // for JSON
#include <memory>                        // for make_shared
#include <sstream>                       // for ostringstream
#include <string>                        // for basic_string, string

namespace {

using credence::language::hir::Data_Kind;

/**
 * @brief Make the HIR of `x = 5 + 3`
 */
Data_Kind::Kind make_assignment()
{
    auto literal = [](int value) {
        auto kind = std::make_shared<Data_Kind>();
        kind->value = credence::language::literal::Literal{
            value, { "int", 4UL }
        };
        return kind;
    };
    auto relation = std::make_shared<Data_Kind>();
    relation->value = Data_Kind::Relation{
        credence::language::type::Operator::B_ADD, { literal(5), literal(3) }
    };
    return Data_Kind::Symbol{ credence::language::hir::make_lvalue("x"),
        relation };
}

} // namespace

TEST_CASE("print_ast")
{
    auto node = credence::util::AST::object();
    node["node"] = "assignment_expression";
    node["root"] = credence::util::AST::array();
    node["root"][0] = "=";
    node["left"]["node"] = "lvalue";
    node["left"]["root"] = "x";
    node["right"]["node"] = "string_literal";
    node["right"]["root"] = "\"hi\"";
    std::ostringstream os{};
    credence::language::print_ast(os, node);
    CHECK(os.str() == "assignment_expression =\n"
                      "├── lvalue \"x\"\n"
                      "└── string_literal \"hi\"\n");
}

TEST_CASE("print_hir")
{
    std::ostringstream os{};
    credence::language::print_hir(os, make_assignment());
    CHECK(os.str() == "symbol\n"
                      "├── lvalue x\n"
                      "└── relation +\n"
                      "    ├── literal 5:int:4\n"
                      "    └── literal 3:int:4\n");
}

TEST_CASE("hir_to_string")
{
    CHECK(credence::language::hir_to_string(make_assignment()) ==
          "Symbol(LValue(x), Relation(+, Literal(5:int:4), Literal(3:int:4)))");
}
