#ifndef MATH_PARSER_H
#define MATH_PARSER_H

#include "expression_types.h"
#include <vector>
#include <string>

namespace math_ast {

class Parser {
public:
    explicit Parser(const std::vector<Token>& tokens);
    std::vector<AstNodePtr> parse_document();
    const std::vector<std::string>& get_errors() const;

private:
    const std::vector<Token>& tokens;
    size_t current = 0;
    std::vector<std::string> errors;
    bool in_pipe_ = false;

    const Token& peek() const;
    bool check(TokenKind kind) const;
    bool accept(TokenKind kind);
    void error(const std::string& message);
    bool expect(TokenKind kind, const std::string& message);

    AstNodePtr parse_relation();
    AstNodePtr parse_addition();
    AstNodePtr parse_multiplication();
    AstNodePtr parse_unary();
    AstNodePtr parse_postfix();
    AstNodePtr parse_script();
    AstNodePtr parse_argument_list();
    AstNodePtr parse_atom();

    // Specialized atom parsers
    AstNodePtr parse_number();
    AstNodePtr parse_identifier();
    AstNodePtr parse_greek();
    AstNodePtr parse_command();
    AstNodePtr parse_parentheses(bool stretchy);
    AstNodePtr parse_brackets(bool stretchy);
    AstNodePtr parse_module(bool stretchy);
    AstNodePtr parse_braces();
    AstNodePtr parse_environment();

    bool expects_arg_in_brace(const std::string& name) const;
};

} // namespace math_ast

#endif // MATH_PARSER_H


