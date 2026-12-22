#include "math_parser.h"

namespace math_ast
{

Parser::Parser(const std::vector<Token>& tokens) : tokens(tokens) {}

const Token& Parser::peek() const { return tokens[current]; }
bool Parser::check(TokenKind kind) const { return peek().kind == kind; }
bool Parser::accept(TokenKind kind) {
    if (!check(kind)) return false;
    ++current;
    return true;
}
void Parser::error(const std::string& message) {
    errors.push_back("Синтаксическая ошибка в позиции " + std::to_string(peek().position) + ": " + message);
}
bool Parser::expect(TokenKind kind, const std::string& message) {
    if (accept(kind)) return true;
    error(message + ", получено: " + token_name(peek().kind));
    return false;
}

/* relation: a = b, a = b, c = d */
AstNodePtr Parser::parse_relation() {
    AstNodePtr result = parse_addition();
    if (!result) return nullptr;
    while (accept(TokenKind::Equal)) {
        AstNodePtr right = parse_addition();
        if (!right) return nullptr;
        result = std::make_unique<BinaryOperation>("=", std::move(result), std::move(right));
    }
    while (accept(TokenKind::Comma)) {
        AstNodePtr right = parse_relation();
        if (!right) return nullptr;
        result = std::make_unique<BinaryOperation>(",", std::move(result), std::move(right));
    }
    return result;
}

/* addition: a + b, a - b */
AstNodePtr Parser::parse_addition() {
    AstNodePtr result = parse_multiplication();
    if (!result) return nullptr;
    while (check(TokenKind::Plus) || check(TokenKind::Minus)) {
        const std::string op = peek().text;
        ++current;
        AstNodePtr right = parse_multiplication();
        if (!right) return nullptr;
        result = std::make_unique<BinaryOperation>(op, std::move(result), std::move(right));
    }
    return result;
}

/* multiplication: a * b, a / b, implicit */
AstNodePtr Parser::parse_multiplication() {
    AstNodePtr result = parse_unary();
    if (!result) return nullptr;
    while (true) {
        if (check(TokenKind::Star) || check(TokenKind::Slash)) {
            const std::string op = peek().text;
            ++current;
            AstNodePtr right = parse_unary();
            if (!right) return nullptr;
            result = std::make_unique<BinaryOperation>(op, std::move(result), std::move(right));
            continue;
        }
        const bool starts_implicit = check(TokenKind::Number) || check(TokenKind::Identifier) ||
            check(TokenKind::Greek) || check(TokenKind::Command) || check(TokenKind::LParen) ||
            check(TokenKind::LBrace) || check(TokenKind::LBracket) || (check(TokenKind::Pipe) && !in_pipe_);
        if (!starts_implicit) break;
        AstNodePtr right = parse_unary();
        if (!right) return nullptr;
        result = std::make_unique<BinaryOperation>("*", std::move(result), std::move(right));
    }
    return result;
}

/* unary: -x, +x */
AstNodePtr Parser::parse_unary() {
    if (check(TokenKind::Plus) || check(TokenKind::Minus)) {
        char op = peek().text[0];
        ++current;
        AstNodePtr operand = parse_unary();
        if (!operand) return nullptr;
        return std::make_unique<UnaryOperation>(op, std::move(operand));
    }
    return parse_postfix();
}

/* postfix: x^2, x_i */
AstNodePtr Parser::parse_postfix() {
    AstNodePtr result = parse_atom();
    if (!result) return nullptr;
    while (check(TokenKind::Caret) || check(TokenKind::Underscore)) {
        TokenKind kind = peek().kind;
        ++current;
        AstNodePtr script = parse_script();
        if (!script) return nullptr;
        if (kind == TokenKind::Caret) result = std::make_unique<Power>(std::move(result), std::move(script));
        else result = std::make_unique<Subscript>(std::move(result), std::move(script));
    }
    return result;
}

/* script: x^{2+1} or x^2 */
AstNodePtr Parser::parse_script() {
    if (accept(TokenKind::LBrace)) {
        AstNodePtr res = parse_relation();
        if (!res || !expect(TokenKind::RBrace, "ожидалась закрывающая скобка")) return nullptr;
        return res;
    }
    return parse_atom();
}

/* argument_list: (a * b, c) */
AstNodePtr Parser::parse_argument_list() {
    AstNodePtr result;
    while (!check(TokenKind::RParen) && !check(TokenKind::End)) {
        AstNodePtr argument = parse_relation();
        if (!argument) return nullptr;
        if (!result) result = std::move(argument);
        else result = std::make_unique<BinaryOperation>("*", std::move(result), std::move(argument));
        if (accept(TokenKind::Comma)) continue;
        if (check(TokenKind::RParen)) break;
    }
    if (!result) return std::make_unique<Number>("1");
    return result;
}

/* atom: dispatcher */
AstNodePtr Parser::parse_atom() {
    if (check(TokenKind::Number)) return parse_number();
    if (check(TokenKind::Identifier)) return parse_identifier();
    if (check(TokenKind::Greek)) return parse_greek();
    if (check(TokenKind::Command)) return parse_command();
    if (accept(TokenKind::LParen)) return parse_parentheses();
    if (accept(TokenKind::LBracket)) return parse_brackets();
    if (accept(TokenKind::Pipe)) return parse_module();
    if (accept(TokenKind::LBrace)) return parse_braces();
    error("ожидалось число, имя, греческий символ, команда LaTeX или скобочная группа");
    return nullptr;
}

AstNodePtr Parser::parse_number() {
    std::string value = peek().text; ++current;
    return std::make_unique<Number>(value);
}

AstNodePtr Parser::parse_identifier() {
    std::string name = peek().text; ++current;
    return std::make_unique<Identifier>(name);
}

AstNodePtr Parser::parse_greek() {
    std::string name = peek().text; ++current;
    if (!name.empty() && name.front() == '\\') name.erase(0, 1);
    return std::make_unique<GreekSymbol>(name);
}

AstNodePtr Parser::parse_command() {
    std::string name = peek().text; ++current;
    if (!name.empty() && name.front() == '\\') name.erase(0, 1);

    if (name == "frac") {
        if (!expect(TokenKind::LBrace, "ожидался числитель")) return nullptr;
        AstNodePtr num = parse_relation();
        if (!num || !expect(TokenKind::RBrace, "ожидалась закрывающая скобка числителя")) return nullptr;
        if (!expect(TokenKind::LBrace, "ожидался знаменатель")) return nullptr;
        AstNodePtr den = parse_relation();
        if (!den || !expect(TokenKind::RBrace, "ожидалась закрывающая скобка знаменателя")) return nullptr;
        return std::make_unique<BinaryOperation>("frac", std::move(num), std::move(den));
    }

    if (expects_arg_in_brace(name)) {
        if (!expect(TokenKind::LBrace, "ожидался аргумент")) return nullptr;
        AstNodePtr arg = parse_relation();
        if (!arg || !expect(TokenKind::RBrace, "ожидалась закрывающая скобка")) return nullptr;
        return std::make_unique<CommandWithArgument>(name, std::move(arg));
    }

    if (check(TokenKind::LBrace)) {
        ++current;
        AstNodePtr arg = parse_relation();
        if (!arg || !expect(TokenKind::RBrace, "ожидалась закрывающая скобка")) return nullptr;
        return std::make_unique<CommandWithArgument>(name, std::move(arg));
    }
    return std::make_unique<CommandNode>(name);
}

bool Parser::expects_arg_in_brace(const std::string& name) const {
    static const std::vector<std::string> list = {
        "hat", "mathbf", "sqrt", "mathcal", "text", "mbox", "textrm", 
        "mathrm", "operatorname", "mathbb", "vec", "bar", "overline", 
        "underline", "tilde", "widehat"
    };
    for (const std::string& s : list) if (s == name) return true;
    return false;
}

AstNodePtr Parser::parse_parentheses() {
    if (check(TokenKind::RParen)) return std::make_unique<Number>("1");
    AstNodePtr res = parse_argument_list();
    if (!res || !expect(TokenKind::RParen, "ожидалась закрывающая скобка")) return nullptr;
    return std::make_unique<Group>(std::move(res), "(", ")");
}

AstNodePtr Parser::parse_brackets() {
    AstNodePtr res = parse_relation();
    if (!res || !expect(TokenKind::RBracket, "ожидалась закрывающая скобка")) return nullptr;
    return std::make_unique<Group>(std::move(res), "[", "]");
}

AstNodePtr Parser::parse_module() {
    bool prev = in_pipe_; in_pipe_ = true;
    AstNodePtr res = parse_relation();
    if (!res || !expect(TokenKind::Pipe, "ожидалась закрывающая черта")) { in_pipe_ = prev; return nullptr; }
    in_pipe_ = prev;
    return std::make_unique<Group>(std::move(res), "|", "|");
}

AstNodePtr Parser::parse_braces() {
    AstNodePtr res = parse_relation();
    if (!res || !expect(TokenKind::RBrace, "ожидалась закрывающая скобка")) return nullptr;
    return res;
}

std::vector<AstNodePtr> Parser::parse_document() {
    std::vector<AstNodePtr> formulas;
    while (!check(TokenKind::End)) {
        if (!expect(TokenKind::MathOpen, "ожидалось начало формулы")) return {};
        AstNodePtr formula = parse_relation();
        if (!formula || !expect(TokenKind::MathClose, "ожидался конец формулы")) return {};
        formulas.push_back(std::move(formula));
    }
    if (formulas.empty()) errors.push_back("В документе не найдено ни одной формулы");
    return formulas;
}

const std::vector<std::string>& Parser::get_errors() const { return errors; }

} // namespace math_ast
