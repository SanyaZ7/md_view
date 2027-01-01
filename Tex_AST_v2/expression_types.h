#ifndef EXPRESSION_TYPES_H
#define EXPRESSION_TYPES_H

#include <string>
#include <vector>
#include <memory>
#include <iostream>
#include <sstream>

namespace math_ast {

enum class TokenKind {
    End,
    MathOpen,
    MathClose,
    Number,
    Identifier,
    Greek,
    Command,
    Plus,
    Minus,
    Star,
    Slash,
    Equal,
    Caret,
    Underscore,
    LParen,
    RParen,
    LBrace,
    RBrace,
    LBracket,
    RBracket,
    Pipe,
    Comma,
    Less,
    Greater,
    Amp,
    NewRow
};


struct Token {
    TokenKind kind;
    std::string text;
    size_t position;
    /*
     * true, если перед токеном-разделителем стояли \left или \right:
     * такая скобка должна растянуться по высоте содержимого.
     */
    bool stretchy = false;
};

inline const char* token_name(TokenKind kind) {
    switch (kind) {
        case TokenKind::End: return "конец файла";
        case TokenKind::MathOpen: return "начало формулы";
        case TokenKind::MathClose: return "конец формулы";
        case TokenKind::Number: return "число";
        case TokenKind::Identifier: return "идентификатор";
        case TokenKind::Greek: return "греческий символ";
        case TokenKind::Command: return "команда LaTeX";
        case TokenKind::Plus: return "+";
        case TokenKind::Minus: return "-";
        case TokenKind::Star: return "*";
        case TokenKind::Slash: return "/";
        case TokenKind::Equal: return "=";
        case TokenKind::Caret: return "^";
        case TokenKind::Underscore: return "_";
        case TokenKind::LParen: return "(";
        case TokenKind::RParen: return ")";
        case TokenKind::LBrace: return "{";
        case TokenKind::RBrace: return "}";
        case TokenKind::LBracket: return "[";
        case TokenKind::RBracket: return "]";
        case TokenKind::Pipe: return "|";
        case TokenKind::Comma: return ",";
        case TokenKind::Less: return "<";
        case TokenKind::Greater: return ">";
        case TokenKind::Amp: return "&";
        case TokenKind::NewRow: return "\\\\";
        default: return "неизвестный токен";
    }
}


struct AstNode {
    virtual ~AstNode() = default;
    virtual void print(std::ostream& out) const = 0;
    virtual std::string to_string() const {
        std::ostringstream oss;
        print(oss);
        return oss.str();
    }
};

using AstNodePtr = std::unique_ptr<AstNode>;

struct Number final : AstNode {
    std::string value;
    explicit Number(std::string value) : value(std::move(value)) {}
    void print(std::ostream& out) const override { out << value; }
};

struct Identifier final : AstNode {
    std::string name;
    explicit Identifier(std::string name) : name(std::move(name)) {}
    void print(std::ostream& out) const override { out << name; }
};

struct GreekSymbol final : AstNode {
    std::string name;
    explicit GreekSymbol(std::string name) : name(std::move(name)) {}
    void print(std::ostream& out) const override { out << '\\' << name; }
};

struct CommandNode final : AstNode {
    std::string name;
    explicit CommandNode(std::string name) : name(std::move(name)) {}
    void print(std::ostream& out) const override { out << '\\' << name; }
};

struct CommandWithArgument final : AstNode {
    std::string name;
    AstNodePtr argument;
    /*
     * Опциональный аргумент в квадратных скобках (\sqrt[n]{...}):
     * степень корня. nullptr, если аргумента нет.
     */
    AstNodePtr optional_argument;

    CommandWithArgument(
        std::string name,
        AstNodePtr argument,
        AstNodePtr optional_argument = nullptr
    )
        : name(std::move(name)),
          argument(std::move(argument)),
          optional_argument(std::move(optional_argument)) {
    }

    void print(std::ostream& out) const override {
        out << '\\' << name;

        if (optional_argument) {
            out << '[';
            optional_argument->print(out);
            out << ']';
        }

        out << '{';

        if (argument) {
            argument->print(out);
        }

        out << '}';
    }
};

/*
 * Группировка в скобках.
 *
 * Отдельный узел нужен, чтобы сохранить сами скобки: раньше
 * parser возвращал только содержимое "(...)", и скобки терялись
 * при рендеринге. Поля open/close позволяют выводить разные
 * пары: "(", ")", "[", "]", "|".
 */
struct Group final : AstNode {
    AstNodePtr content;
    std::string open;
    std::string close;
    /*
     * true для скобок, заданных через \left...\right: в display-режиме
     * внешний слой растягивает их по высоте содержимого.
     */
    bool stretchy = false;

    Group(
        AstNodePtr content,
        std::string open,
        std::string close,
        bool stretchy = false
    )
        : content(std::move(content)),
          open(std::move(open)),
          close(std::move(close)),
          stretchy(stretchy) {
    }

    void print(std::ostream& out) const override {
        out << open;

        if (content) {
            content->print(out);
        }

        out << close;
    }
};

struct UnaryOperation final : AstNode {
    char operation;
    AstNodePtr operand;
    UnaryOperation(char operation, AstNodePtr operand)
        : operation(operation), operand(std::move(operand)) {}
    void print(std::ostream& out) const override {
        out << '(' << operation;
        operand->print(out);
        out << ')';
    }
};

struct BinaryOperation final : AstNode {
    std::string operation;
    AstNodePtr left;
    AstNodePtr right;
    BinaryOperation(std::string operation, AstNodePtr left, AstNodePtr right)
        : operation(std::move(operation)), left(std::move(left)), right(std::move(right)) {}
    void print(std::ostream& out) const override {
        out << '(';
        left->print(out);
        out << ' ' << operation << ' ';
        right->print(out);
        out << ')';
    }
};

struct Power final : AstNode {
    AstNodePtr base;
    AstNodePtr exponent;
    Power(AstNodePtr base, AstNodePtr exponent) : base(std::move(base)), exponent(std::move(exponent)) {}
    void print(std::ostream& out) const override {
        out << '(';
        base->print(out);
        out << '^';
        exponent->print(out);
        out << ')';
    }
};

struct Subscript final : AstNode {
    AstNodePtr base;
    AstNodePtr index;
    Subscript(AstNodePtr base, AstNodePtr index) : base(std::move(base)), index(std::move(index)) {}
    void print(std::ostream& out) const override {
        out << '(';
        base->print(out);
        out << '_';
        index->print(out);
        out << ')';
    }
};

/*
 * Окружение матриц и систем: \begin{pmatrix}...\end{pmatrix},
 * \begin{cases}...\end{cases}, \begin{align}...\end{align} и т.п.
 *
 * rows — строки; каждая строка — ячейки, разделённые "&".
 * env хранит имя окружения без аргументов, чтобы renderer
 * мог выбрать разделители (скобки, фигурная скобка, ничего).
 */
struct MatrixEnvironment final : AstNode {
    std::string env;
    /*
     * Спецификация колонок окружения array (\begin{array}{c|c}).
     * Для остальных окружений пустая.
     */
    std::string column_spec;
    /*
     * Индексы строк, перед которыми стоит \hline. Хранится индекс
     * строки в rows: 0 — линия перед первой строкой, rows.size() —
     * линия после последней.
     */
    std::vector<int> hlines;
    std::vector<std::vector<AstNodePtr>> rows;

    MatrixEnvironment(
        std::string env,
        std::vector<std::vector<AstNodePtr>> rows,
        std::string column_spec = std::string(),
        std::vector<int> hlines = std::vector<int>())
        : env(std::move(env)),
          column_spec(std::move(column_spec)),
          hlines(std::move(hlines)),
          rows(std::move(rows)) {}

    void print(std::ostream& out) const override {
        out << "\\begin{" << env << '}';
        if (!column_spec.empty()) out << '{' << column_spec << '}';
        for (const auto& row : rows) {
            out << " | ";
            for (const auto& cell : row) {
                if (cell) cell->print(out);
                out << ' ';
            }
        }
        out << "\\end{" << env << '}';
    }
};

} // namespace math_ast

#endif

