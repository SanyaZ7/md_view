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
        /*
         * \end не может начинать неявное умножение: он закрывает
         * окружение матрицы/системы, а не является операндом.
         */
        const bool command_operand = check(TokenKind::Command) && peek().text != "\\end";
        const bool starts_implicit = check(TokenKind::Number) || check(TokenKind::Identifier) ||
            check(TokenKind::Greek) || command_operand || check(TokenKind::LParen) ||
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
    if (check(TokenKind::LParen)) {
        const bool stretchy = peek().stretchy;
        accept(TokenKind::LParen);
        return parse_parentheses(stretchy);
    }
    if (check(TokenKind::LBracket)) {
        const bool stretchy = peek().stretchy;
        accept(TokenKind::LBracket);
        return parse_brackets(stretchy);
    }
    if (check(TokenKind::Pipe)) {
        const bool stretchy = peek().stretchy;
        accept(TokenKind::Pipe);
        return parse_module(stretchy);
    }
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

    if (name == "begin") return parse_environment();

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
        /*
         * Опциональный аргумент в квадратных скобках:
         * \sqrt[n]{...} — степень корня. Съедается только если он
         * стоит непосредственно перед обязательным аргументом.
         */
        AstNodePtr optional_arg;
        if (name == "sqrt" && check(TokenKind::LBracket)) {
            ++current;
            optional_arg = parse_relation();
            if (!optional_arg || !expect(TokenKind::RBracket, "ожидалась закрывающая скобка степени корня")) {
                return nullptr;
            }
        }

        if (!expect(TokenKind::LBrace, "ожидался аргумент")) return nullptr;
        AstNodePtr arg = parse_relation();
        if (!arg || !expect(TokenKind::RBrace, "ожидалась закрывающая скобка")) return nullptr;
        return std::make_unique<CommandWithArgument>(name, std::move(arg), std::move(optional_arg));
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

AstNodePtr Parser::parse_parentheses(bool stretchy) {
    if (check(TokenKind::RParen)) return std::make_unique<Number>("1");
    AstNodePtr res = parse_argument_list();
    if (!res || !expect(TokenKind::RParen, "ожидалась закрывающая скобка")) return nullptr;
    return std::make_unique<Group>(std::move(res), "(", ")", stretchy);
}

AstNodePtr Parser::parse_brackets(bool stretchy) {
    AstNodePtr res = parse_relation();
    if (!res || !expect(TokenKind::RBracket, "ожидалась закрывающая скобка")) return nullptr;
    return std::make_unique<Group>(std::move(res), "[", "]", stretchy);
}

AstNodePtr Parser::parse_module(bool stretchy) {
    bool prev = in_pipe_; in_pipe_ = true;
    AstNodePtr res = parse_relation();
    if (!res || !expect(TokenKind::Pipe, "ожидалась закрывающая черта")) { in_pipe_ = prev; return nullptr; }
    in_pipe_ = prev;
    return std::make_unique<Group>(std::move(res), "|", "|", stretchy);
}

AstNodePtr Parser::parse_braces() {
    AstNodePtr res = parse_relation();
    if (!res || !expect(TokenKind::RBrace, "ожидалась закрывающая скобка")) return nullptr;
    return res;
}

/*
 * \begin{env} ... \end{env}: матрицы и системы.
 *
 * Ячейки разделены "&" (TokenKind::Amp), строки — "\\ " (TokenKind::NewRow).
 * parse_relation() не поглощает эти токены, поэтому они остаются
 * текущими и завершают текущую ячейку/строку.
 */
AstNodePtr Parser::parse_environment() {
    if (!expect(TokenKind::LBrace, "ожидалось имя окружения")) return nullptr;
    if (!check(TokenKind::Identifier)) {
        error("ожидалось имя окружения");
        return nullptr;
    }
    const std::string env = peek().text;
    ++current;
    if (!expect(TokenKind::RBrace, "ожидалась закрывающая скобка имени окружения")) return nullptr;

    static const std::vector<std::string> known = {
        "matrix", "pmatrix", "bmatrix", "Bmatrix", "vmatrix", "cases", "aligned", "align", "array"
    };
    bool known_env = false;
    for (const std::string& candidate : known) {
        if (candidate == env) { known_env = true; break; }
    }
    if (!known_env) {
        error("неизвестное окружение '" + env + "'");
        return nullptr;
    }

    /*
     * У array после имени окружения идёт обязательный аргумент со
     * спецификацией колонок: \begin{array}{c|c}. Съедаем его
     * сбалансированно и сохраняем, чтобы внешний слой мог нарисовать
     * вертикальные линии.
     */
    std::string column_spec;
    if (env == "array" && accept(TokenKind::LBrace)) {
        int depth = 1;
        while (depth > 0) {
            if (check(TokenKind::End) || check(TokenKind::MathClose)) {
                error("не закрыта спецификация колонок окружения 'array'");
                return nullptr;
            }
            if (check(TokenKind::LBrace)) {
                ++depth;
            } else if (check(TokenKind::RBrace)) {
                --depth;
                if (depth == 0) {
                    ++current;
                    break;
                }
            }
            column_spec += peek().text;
            ++current;
        }
    }

    std::vector<std::vector<AstNodePtr>> rows;
    std::vector<AstNodePtr> row;
    std::vector<int> hlines;

    while (true) {
        /*
         * \hline — горизонтальная линия перед очередной строкой.
         * Парсер её не строит, а запоминает позицию: внешний слой
         * рисует линию между строками.
         */
        if (check(TokenKind::Command) && peek().text == "\\hline") {
            ++current;
            hlines.push_back(static_cast<int>(rows.size()));
            continue;
        }
        if (check(TokenKind::Command) && peek().text == "\\end") {
            ++current;
            if (!expect(TokenKind::LBrace, "ожидалось имя окружения после \\end")) return nullptr;
            if (!check(TokenKind::Identifier) || peek().text != env) {
                error("ожидалось \\end{" + env + "}");
                return nullptr;
            }
            ++current;
            if (!expect(TokenKind::RBrace, "ожидалась закрывающая скобка")) return nullptr;
            break;
        }
        if (check(TokenKind::End) || check(TokenKind::MathClose)) {
            error("окружение '" + env + "' не закрыто");
            return nullptr;
        }

        /*
         * Ячейка может начинаться с "=" (align с `a &= b`): точка
         * выравнивания стоит перед оператором. Префиксный "=" храним
         * как UnaryOperation — renderer рисует его маркером оператора.
         */
        AstNodePtr cell;
        if (check(TokenKind::Equal)) {
            ++current;
            AstNodePtr operand = parse_relation();
            if (!operand) return nullptr;
            cell = std::make_unique<UnaryOperation>('=', std::move(operand));
        } else {
            cell = parse_relation();
        }
        if (!cell) return nullptr;
        row.push_back(std::move(cell));
        if (accept(TokenKind::Amp)) continue;
        if (accept(TokenKind::NewRow)) {
            rows.push_back(std::move(row));
            row.clear();
            continue;
        }
        /*
         * Ячейка закончилась без разделителя: дальше должен идти
         * \end{...} (проверка на вершине цикла) либо некорректный
         * токен, который parse_relation() разберёт как ещё одну
         * ячейку или вернёт ошибку.
         */
        continue;
    }

    if (!row.empty()) rows.push_back(std::move(row));
    if (rows.empty()) rows.push_back(std::vector<AstNodePtr>());
    return std::make_unique<MatrixEnvironment>(
        env,
        std::move(rows),
        std::move(column_spec),
        std::move(hlines));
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
