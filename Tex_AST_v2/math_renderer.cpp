#include "math_renderer.h"

#include "math_lexer.h"
#include "math_parser.h"
#include "math_renderer_html.h"
#include "math_renderer_symbols.h"

#include <memory>
#include <string>
#include <vector>

namespace math_ast {

/*
 * True, если «правый край» выражения — команда пробела.
 *
 * Цепочка `a \quad b \quad c` разбирается как `*((a, \quad), b), \quad), c`,
 * поэтому проверка идёт по правым операндам вложенного неявного умножения.
 */
static inline bool ends_with_space_command(const AstNode& node) {
    if (const CommandNode* command = dynamic_cast<const CommandNode*>(&node)) return is_space_command(command->name);
    if (const BinaryOperation* binary = dynamic_cast<const BinaryOperation*>(&node)) {
        return binary->operation == "*" && binary->right && ends_with_space_command(*binary->right);
    }
    return false;
}

/*
 * Пара операндов неявного умножения, которая пишется слитно, без межсимвольного пробела:
 *
 *   \mathrm{d}x, \mathbb{R}x, \text{...}x   — форматирование
 *   \max(a,b), \operatorname{sign}(x)       — функция перед "("
 *   a\,b, a \quad b                         — команда пробела
 *
 * \log x и \sin x, наоборот, остаются с пробелом: это имя функции и отдельный аргумент.
 */
static inline bool is_tight_pair(const AstNode& left_node, const AstNode& right_node) {
    if (const CommandWithArgument* command = dynamic_cast<const CommandWithArgument*>(&left_node)) {
        return is_formatting_name(command->name);
    }

    if (const CommandNode* command = dynamic_cast<const CommandNode*>(&right_node)) return is_space_command(command->name);
    if (ends_with_space_command(left_node)) return true;

    if (const CommandNode* command = dynamic_cast<const CommandNode*>(&left_node)) {
        /* \{ перед матрицей (система с \left\{ \begin{aligned}) пишется слитно. */
        if (command->name == "{" || command->name == "}") return true;
        if (!is_operator_name(command->name)) return false;
        const Group* group = dynamic_cast<const Group*>(&right_node);
        return group != nullptr && group->open == "(";
    }

    return false;
}

static std::string render_node(const AstNode& node);

/*
 * У окружения нет собственных разделителей (matrix/aligned/align/array):
 * скобки вокруг них задаются отдельно (\left\{ ... \right. или [ ... ]).
 */
static inline bool matrix_has_own_delimiters(const std::string& env) {
    return !(env == "matrix" || env == "aligned" || env == "align" || env == "array");
}

static inline bool is_brace_command(const CommandNode& command) {
    return command.name == "{" || command.name == "}";
}

/*
 * Рендер матрицы/системы. left_override/right_override позволяют
 * приклеить к окружению без собственных разделителей скобку от
 * \left\{ / \right\} или группирующих скобок.
 */
static std::string render_matrix_environment(
    const MatrixEnvironment& matrix,
    const std::string& left_override,
    const std::string& right_override)
{
    /*
     * U+E065 открывает спецификацию колонок array (c|c) перед
     * общим разделителем U+E064. U+E066 — отметка \hline в начале
     * строки (или после последней строки). U+E067/U+E068 — явные
     * левый/правый разделители. Внешний слой рисует по ним линии
     * и скобки.
     */
    std::string result = encode_pua_marker(0xE060) + escape_html(matrix.env);
    if (!matrix.column_spec.empty()) {
        result += encode_pua_marker(0xE065) + escape_html(matrix.column_spec);
    }
    if (!left_override.empty()) {
        result += encode_pua_marker(0xE067) + escape_html(left_override);
    }
    if (!right_override.empty()) {
        result += encode_pua_marker(0xE068) + escape_html(right_override);
    }
    result += encode_pua_marker(0xE064);

    auto has_hline = [&matrix](std::size_t row_index) {
        for (int index : matrix.hlines) {
            if (index == static_cast<int>(row_index)) return true;
        }
        return false;
    };

    for (std::size_t r = 0; r < matrix.rows.size(); ++r) {
        if (r != 0) result += encode_pua_marker(0xE062);
        if (has_hline(r)) result += encode_pua_marker(0xE066);

        const std::vector<AstNodePtr>& row = matrix.rows[r];
        for (std::size_t c = 0; c < row.size(); ++c) {
            if (c != 0) result += encode_pua_marker(0xE063);
            if (row[c]) result += render_node(*row[c]);
        }
    }

    if (has_hline(matrix.rows.size())) result += encode_pua_marker(0xE066);

    return result + encode_pua_marker(0xE061);
}

static inline std::string render_node(const AstNode& node) {
    /*
     * Число.
     */
    if (const Number* number = dynamic_cast<const Number*>(&node)) return escape_html(number->value);

    /*
     * Обычный идентификатор.
     *
     * Теперь \hat и \mathbf сюда не попадают: для них parser создаёт CommandWithArgument.
     */
    if (const Identifier* identifier = dynamic_cast<const Identifier*>(&node)) {
        return std::string("<i>") + escape_html(identifier->name) + "</i>";
    }

    /*
     * Греческий символ или специальный символ, представленный узлом GreekSymbol.
     */
    if (const GreekSymbol* greek = dynamic_cast<const GreekSymbol*>(&node)) {
        const std::string symbol = greek_symbol(greek->name);
        if (!symbol.empty()) return escape_html(symbol);
        return escape_html(std::string("\\") + greek->name);
    }

    /*
     * Группировка в скобках.
     *
     * Скобки сохраняются как обычный текст вокруг содержимого, чтобы они не терялись при выводе
     * (например, \Psi(\mathbf{r}, t)).
     */
    if (const Group* group = dynamic_cast<const Group*>(&node)) {
        /*
         * [ \begin{array}...\end{array} ]: скобки группы становятся
         * разделителями матрицы и растягиваются по её высоте.
         */
        if (const MatrixEnvironment* matrix = dynamic_cast<const MatrixEnvironment*>(group->content.get())) {
            if (!matrix_has_own_delimiters(matrix->env)) {
                return render_matrix_environment(*matrix, group->open, group->close);
            }
        }

        const std::string content = group->content ? render_node(*group->content) : std::string();
        return escape_html(group->open) + content + escape_html(group->close);
    }

    /*
     * Команда без аргументов:
     *
     *   \gamma
     *   \varepsilon
     *   \cdot
     *   \mu
     */
    if (const CommandNode* command = dynamic_cast<const CommandNode*>(&node)) {
        /*
         * Команды пробелов отдают готовый HTML, поэтому экранирование к ним не применяется.
         */
        if (is_space_command(command->name)) return space_command_html(command->name);

        const std::string symbol = command_symbol(command->name);
        if (!symbol.empty()) return escape_html(symbol);

        /*
         * Неизвестная команда без аргумента: печатаем её имя прямым шрифтом, без обратной косой черты,
         * чтобы в предпросмотре не появлялось «\foo».
         */
        return escape_html(command->name);
    }

    /*
     * Команда с одним аргументом:
     *
     *   \hat{H}
     *   \mathbf{r}
     *   \sqrt{x}
     *   \mathcal{L}
     */
    if (const CommandWithArgument* command = dynamic_cast<const CommandWithArgument*>(&node)) {
        const std::string& name = command->name;
        const std::string argument = command->argument ? render_node(*command->argument) : std::string();

        if (name == "hat") {
            /*
             * \hat передаётся внешнему слою как маркерная последовательность PUA (U+E020..U+E021).
             * MarkdownGraphicsView превратит её в inline-объект, который рисует circumflex точно над аргументом
             * (QTextDocument игнорирует CSS-позиционирование, поэтому прежний вариант с position:absolute давал смещение шапки).
             *
             * Аргумент не экранируется: внешний слой перечитывает его как HTML в мини-документе
             * (FractionObject::makePartDocument), поэтому экранирование показывало бы «<i>H</i>» literal.
             */
            return encode_pua_marker(0xE020) + argument + encode_pua_marker(0xE021);
        }

        if (name == "mathbf") {
            /*
             * Сохраняем математический курсив и добавляем жирность.
             */
            return std::string("<span style=\"font-weight:bold;font-style:italic;\">") + argument + "</span>";
        }

        if (name == "sqrt") {
            /*
             * \sqrt передаётся внешнему слою как маркерная последовательность PUA (U+E010..U+E011).
             * MarkdownGraphicsView превратит её в inline-объект, который рисует radical слева и полную
             * надчёркивающую черту (vinculum) над всем подкорренным выражением.
             */
            return encode_pua_marker(0xE010) + argument + encode_pua_marker(0xE011);
        }

        if (name == "mathcal") return std::string("<span class=\"math-cal\">") + argument + "</span>";

        /*
         * Текст и прямые шрифты внутри формулы: \text{…}, \mathrm{…}, \operatorname{…}, \mbox{…},
         * \textrm{…} — выводятся прямым шрифтом без курсива.
         */
        if (name == "text" || name == "mathrm" || name == "operatorname" || name == "mbox" || name == "textrm") {
            return upright_html(argument);
        }

        /*
         * \mathbb{R} — двухшрифтовые буквы (ℝ, ℕ, ℤ, ℚ, ℂ).
         * Берём исходное имя из AST, чтобы заменить именно буквы, а не готовую HTML-разметку.
         */
        if (name == "mathbb") {
            if (command->argument) {
                if (const Identifier* identifier = dynamic_cast<const Identifier*>(command->argument.get())) {
                    return escape_html(double_struck(identifier->name));
                }
            }
            return escape_html(double_struck(argument));
        }

        /*
         * \overline{...} передаётся внешнему слою как маркерная последовательность PUA (U+E050..U+E051).
         * Внешний слой рисует черту по всей ширине аргумента inline-объектом.
         * Комбинируемый U+0305 не подходит: он ставится только над последним символом.
         */
        if (name == "overline") return encode_pua_marker(0xE050) + argument + encode_pua_marker(0xE051);

        /*
         * Акценты: \vec{v}, \bar{x}, \tilde{x}, \underline{x}.
         * Знак добавляется комбинируемым символом сразу после аргумента.
         */
        if (name == "vec" || name == "bar" || name == "underline" || name == "tilde" || name == "widehat") {
            return std::string("<i>") + plain_letters(argument) + combining_above(name) + "</i>";
        }

        /*
         * Неизвестная команда с аргументом: показываем только аргумент прямым шрифтом,
         * чтобы в предпросмотре не появлялось «\foo{…}».
         */
        return upright_html(argument);
    }

    /*
     * Унарный плюс или минус.
     */
    if (const UnaryOperation* unary = dynamic_cast<const UnaryOperation*>(&node)) {
        /*
         * Префиксный "=" (точка выравнивания в align `a &= b`) рисуется
         * с обычным отступом оператора, чтобы не прижиматься к операнду.
         */
        if (unary->operation == '=') {
            return "<span class=\"math-op\"> " + axis_operator_marker("=") + " </span>" + render_node(*unary->operand);
        }
        return axis_operator_marker(std::string(1, unary->operation)) + render_node(*unary->operand);
    }

    /*
     * Бинарные операции.
     */
    if (const BinaryOperation* binary = dynamic_cast<const BinaryOperation*>(&node)) {
        /*
         * \left\{ \begin{aligned}...\end{aligned} \right. :
         * лексер выбрасывает \left/\right, поэтому \{ остаётся
         * отдельным узлом перед матрицей. Приклеиваем его к матрице,
         * чтобы скобка растянулась по высоте системы.
         */
        if (binary->operation == "*") {
            if (const BinaryOperation* inner = dynamic_cast<const BinaryOperation*>(binary->left.get())) {
                if (inner->operation == "*") {
                    const CommandNode* left_command = dynamic_cast<const CommandNode*>(inner->left.get());
                    const MatrixEnvironment* matrix = dynamic_cast<const MatrixEnvironment*>(inner->right.get());
                    const CommandNode* right_command = dynamic_cast<const CommandNode*>(binary->right.get());
                    if (left_command && matrix && right_command &&
                        is_brace_command(*left_command) && is_brace_command(*right_command) &&
                        !matrix_has_own_delimiters(matrix->env)) {
                        return render_matrix_environment(
                            *matrix,
                            command_symbol(left_command->name),
                            command_symbol(right_command->name));
                    }
                }
            }

            if (const CommandNode* left_command = dynamic_cast<const CommandNode*>(binary->left.get())) {
                if (const MatrixEnvironment* matrix = dynamic_cast<const MatrixEnvironment*>(binary->right.get())) {
                    if (is_brace_command(*left_command) &&
                        !matrix_has_own_delimiters(matrix->env)) {
                        return render_matrix_environment(
                            *matrix,
                            command_symbol(left_command->name),
                            std::string());
                    }
                }
            }
        }

        const std::string left = render_node(*binary->left);
        const std::string right = render_node(*binary->right);

        /*
         * ВАЖНО:
         *
         * "frac" создаётся parser-ом только для:
         *
         *   \frac{a}{b}
         *
         * Обычный оператор "/" сюда не попадает и отображается как обычный inline-оператор.
         */
        if (binary->operation == "frac") {
            /*
             * QTextDocument игнорирует display:inline-table, поэтому любая <table> разбивает строку.
             *
             * Дробь передаётся во внешний слой как маркерный токен из символов Private Use Area:
             *
             *   U+E000 <числитель> U+E001 <знаменатель> U+E002
             *
             * Числитель и знаменатель HTML-экранируются, чтобы QTextDocument не применил их теги (<i>, <sup>) к
             * символам токена, а сохранил как литеральный текст. MarkdownGraphicsView извлечёт их и отрисует дробь
             * inline-объектом (QTextObjectInterface), который не вызывает переноса строки.
             */
            const char16_t frac_begin = 0xE000;
            const char16_t frac_sep = 0xE001;
            const char16_t frac_end = 0xE002;

            /*
             * Числитель и знаменатель передаются как HTML, без экранирования: внешний слой перечитывает
             * их в мини-документе объекта, где теги <i>, <sub>, <sup> и вложенные маркеры снова обрабатываются штатно.
             */
            return encode_fraction_marker(frac_begin) + left + encode_fraction_marker(frac_sep) + right + encode_fraction_marker(frac_end);
        }

        /*
         * Неявное умножение.
         *
         * Слитно пишутся \mathrm{d}x, \max(a,b), a\,b; \log x и \sin x, наоборот, сохраняют пробел.
         */
        if (binary->operation == "*") {
            if (is_tight_pair(*binary->left, *binary->right)) return left + right;
            return left + "<span class=\"math-mul\">&#8239;</span>" + right;
        }

        /*
         * Запятая: разделитель аргументов, а не оператор.
         * Идёт сразу за левым операндом, отделена от него обычным пробелом.
         */
        if (binary->operation == ",") return left + "<span class=\"math-op\">,</span> " + right;

        /*
         * Операторы на математической оси (=, +, -) передаются внешнему слою маркерами, чтобы выровнять их
         * по середине x-height. Слэш / сидит на базовой линии и остаётся обычным текстом.
         */
        if (binary->operation == "+" || binary->operation == "-" || binary->operation == "=") {
            return left + "<span class=\"math-op\"> " + axis_operator_marker(binary->operation) + " </span>" + right;
        }

        /*
         * Сюда попадают:
         *
         *   /
         *
         * Обычное деление отображается горизонтально, а не таблицей.
         */
        return left + "<span class=\"math-op\"> " + escape_html(binary->operation) + " </span>" + right;
    }

    /*
     * Степень.
     *
     * Тонкий пробел в начале <sup> отодвигает показатель вправо на ~2px, чтобы он не сливался с курсивной
     * буквой (в Qt HTML нет другого способа задать отступ внутри inline-элемента: padding/margin игнорируются).
     */
    if (const Power* power = dynamic_cast<const Power*>(&node)) {
        return render_node(*power->base) + "<sup>&#8201;" + render_node(*power->exponent) + "</sup>";
    }

    /*
     * Нижний индекс.
     */
    if (const Subscript* subscript = dynamic_cast<const Subscript*>(&node)) {
        return render_node(*subscript->base) + "<sub>" + render_node(*subscript->index) + "</sub>";
    }

    /*
     * Окружения матриц и систем передаются внешнему слою маркерной
     * последовательностью PUA:
     *
     *   U+E060 <имя окружения> U+E064 <ячейка> [U+E063 <ячейка>]*
     *           [U+E062 <строка>]* U+E061
     *
     * U+E062 разделяет строки, U+E063 — ячейки внутри строки.
     * MarkdownMathObjects превращает последовательность в inline-объект
     * MatrixObject, который рисует сетку ячеек и разделители
     * (скобки у pmatrix, квадратные у bmatrix, фигурная у cases).
     */
    if (const MatrixEnvironment* matrix = dynamic_cast<const MatrixEnvironment*>(&node)) {
        return render_matrix_environment(*matrix, std::string(), std::string());
    }

    return escape_html(node.to_string());
}

std::string render_inline_formula(const std::string& source) {
    /*
     * Lexer ожидает математические delimiters. Поэтому исходную inline-формулу оборачиваем в одиночные долларовые delimiters.
     */
    const std::string wrapped = std::string("$") + source + "$";
    Lexer lexer(wrapped);
    const std::vector<Token> tokens = lexer.run();
    Parser parser(tokens);
    const std::vector<AstNodePtr> formulas = parser.parse_document();
    std::vector<std::string> errors = lexer.get_errors();
    const std::vector<std::string>& parser_errors = parser.get_errors();
    errors.insert(errors.end(), parser_errors.begin(), parser_errors.end());

    if (!errors.empty() || formulas.empty()) return inline_error_html(source, errors);

    std::string rendered;
    for (const AstNodePtr& formula : formulas) {
        if (!formula) return inline_error_html(source, errors);
        rendered += render_node(*formula);
    }

    return std::string("<span class=\"math-inline\" style=\"white-space:nowrap;\">") + rendered + "</span>";
}

std::string render_block_formula(const std::string& source) {
    std::string formula = trim(source);

    /*
     * Поддержка содержимого вида:

           $$
           x^2 + y^2
           $$

       или:

           \[
           x^2 + y^2
           \]
    */
    if (formula.size() >= 4 && formula.compare(0, 2, "$$") == 0 && formula.compare(formula.size() - 2, 2, "$$") == 0) {
        formula = formula.substr(2, formula.size() - 4);
    } else if (formula.size() >= 4 && formula.compare(0, 2, "\\[") == 0 && formula.compare(formula.size() - 2, 2, "\\]") == 0) {
        formula = formula.substr(2, formula.size() - 4);
    }

    formula = trim(formula);

    /*
     * render_inline_formula() работает с формулой в одну строку.
     * Для MathBlock заменяем переводы строк пробелами.
     */
    std::string single_line;
    single_line.reserve(formula.size());
    bool previous_was_space = false;

    for (char symbol : formula) {
        const bool is_space = symbol == ' ' || symbol == '\t' || symbol == '\r' || symbol == '\n';
        if (is_space) {
            if (!previous_was_space) {
                single_line.push_back(' ');
                previous_was_space = true;
            }
        } else {
            single_line.push_back(symbol);
            previous_was_space = false;
        }
    }

    single_line = trim(single_line);
    const std::string inline_result = render_inline_formula(single_line);

    if (inline_result.find("class=\"math-error\"") != std::string::npos) {
        std::vector<std::string> errors;
        errors.push_back("Ошибка математической формулы");
        return block_error_html(source, errors);
    }

    const std::size_t content_start = inline_result.find('>');
    const std::size_t content_end = inline_result.rfind("</span>");

    if (content_start == std::string::npos || content_end == std::string::npos || content_end <= content_start) {
        return std::string("<div class=\"math-block\" style=\"margin:12px 0;text-align:center;\">") + inline_result + "</div>";
    }

    const std::string content = inline_result.substr(content_start + 1, content_end - content_start - 1);
    return std::string("<div class=\"math-block\" style=\"margin:12px 0;text-align:center;\">") + content + "</div>";
}

} // namespace math_ast

