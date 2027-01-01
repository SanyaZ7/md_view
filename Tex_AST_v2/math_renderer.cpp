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
/*
 * True, если «правый край» выражения — закрывающая скобка группы:
 * `(n+1)(2n+1)` разбирается как `(n+1) * (2n+1)`, а `n(n+1)(2n+1)`
 * — как `(n * (n+1)) * (2n+1)`, поэтому проверка идёт по правым
 * операндам вложенного неявного умножения.
 */
static inline bool ends_with_closing_group(const AstNode& node) {
    if (const Group* group = dynamic_cast<const Group*>(&node)) return group->close == ")";
    if (const BinaryOperation* binary = dynamic_cast<const BinaryOperation*>(&node)) {
        return binary->operation == "*" && binary->right && ends_with_closing_group(*binary->right);
    }
    return false;
}

static inline bool is_tight_pair(const AstNode& left_node, const AstNode& right_node) {
    if (const CommandWithArgument* command = dynamic_cast<const CommandWithArgument*>(&left_node)) {
        return is_formatting_name(command->name);
    }

    if (const CommandNode* command = dynamic_cast<const CommandNode*>(&right_node)) return is_space_command(command->name);
    if (ends_with_space_command(left_node)) return true;

    /*
     * Функция или выражение перед "(" пишется слитно: \max(a,b).
     * Но после закрывающей скобки перед следующей открывающей остаётся
     * тонкий пробел: (n+1)(2n+1) не слипается. Курсивная буква перед
     * "(" тоже отделяется тонким пробелом: правый наклон f, n, ...
     * иначе наезжает на скобку.
     */
    if (const Group* group = dynamic_cast<const Group*>(&right_node)) {
        if (group->open == "(") {
            if (ends_with_closing_group(left_node)) return false;
            if (dynamic_cast<const Identifier*>(&left_node)) return false;
            return true;
        }
    }

    /*
     * Цифра перед буквой или скобкой пишется слитно: 2n, 2(n+1).
     */
    if (dynamic_cast<const Number*>(&left_node)) return true;

    if (const CommandNode* command = dynamic_cast<const CommandNode*>(&left_node)) {
        /* \{ перед матрицей (система с \left\{ \begin{aligned}) пишется слитно. */
        if (command->name == "{" || command->name == "}") return true;
        if (!is_operator_name(command->name)) return false;
        const Group* group = dynamic_cast<const Group*>(&right_node);
        return group != nullptr && group->open == "(";
    }

    return false;
}

/*
 * Режим набора формулы: display включается для блочных формул
 * ($...$). В нём крупные операторы увеличиваются, пределы \sum и
 * \lim ставятся сверху/снизу, а дроби набираются полным размером.
 */
struct RenderContext {
    bool display = false;
    /*
     * compact включается внутри пределов и индексов: там операторы
     * набираются без пробелов (i=1, а не i = 1), как в TeX.
     */
    bool compact = false;
};

static std::string render_node(const AstNode& node, const RenderContext& ctx);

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
     * Ячейки матрицы в TeX набираются text-стилем, поэтому внутри них
     * не включаем display-режим даже для блочной формулы.
     */
    const RenderContext cell_context{false};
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
            if (row[c]) result += render_node(*row[c], cell_context);
        }
    }

    if (has_hline(matrix.rows.size())) result += encode_pua_marker(0xE066);

    return result + encode_pua_marker(0xE061);
}

/*
 * Маркер крупного оператора:
 *
 *   U+E070 <символ> U+E071 <режим> U+E072 <нижний предел> U+E073 <верхний предел> U+E074
 *
 * Режим: 'a' — пределы сверху/снизу, глиф увеличен (\sum);
 *        'b' — пределы сверху/снизу, глиф обычный (\lim);
 *        's' — пределы справа, глиф увеличен (\int).
 */
static std::string big_operator_marker(const std::string& symbol, char mode,
                                       const std::string& low, const std::string& high)
{
    return encode_pua_marker(0xE070) + escape_html(symbol) + encode_pua_marker(0xE071) + std::string(1, mode) +
           encode_pua_marker(0xE072) + low + encode_pua_marker(0xE073) + high + encode_pua_marker(0xE074);
}

/*
 * Маркер степени/индекса:
 *
 *   U+E090 <режим 'u'|'d'> U+E091 <HTML> U+E092
 *
 * Внешний слой рисует содержимое скриптовым размером 0.7
 * с управляемой посадкой (как в TeX), а не через <sup>/<sub>.
 */
static std::string script_marker(char mode, const std::string& html)
{
    return encode_pua_marker(0xE090) + std::string(1, mode) + encode_pua_marker(0xE091) + html +
           encode_pua_marker(0xE092);
}

/*
 * Маркер пары скриптов (нижний + верхний столбиком):
 *
 *   U+E093 <нижний HTML> U+E094 <верхний HTML> U+E095
 */
static std::string script_pair_marker(const std::string& low, const std::string& high)
{
    return encode_pua_marker(0xE093) + low + encode_pua_marker(0xE094) + high + encode_pua_marker(0xE095);
}

static char operator_mode(const std::string& name)
{
    if (is_integral_operator_name(name)) return 's';
    if (is_big_operator_name(name)) return 'a';
    return 'b';
}

/*
 * Маркер растяжимых скобок:
 *
 *   U+E075 U+E076 <левая> U+E077 <правая> U+E078 <содержимое> U+E079
 */
static std::string delimiter_marker(const std::string& left, const std::string& right, const std::string& content)
{
    return encode_pua_marker(0xE075) + encode_pua_marker(0xE076) + escape_html(left) +
           encode_pua_marker(0xE077) + escape_html(right) + encode_pua_marker(0xE078) + content +
           encode_pua_marker(0xE079);
}

/*
 * Достаёт из узла Power/Subscript оператор с его пределами.
 * Возвращает true, если база цепочки — команда; имя проверяет вызывающий.
 */
static bool extract_scripted_operator(const AstNode& node, std::string* name,
                                      const AstNode** low, const AstNode** high)
{
    *low = nullptr;
    *high = nullptr;

    if (const Power* power = dynamic_cast<const Power*>(&node)) {
        *high = power->exponent.get();
        if (const Subscript* sub = dynamic_cast<const Subscript*>(power->base.get())) {
            if (const CommandNode* command = dynamic_cast<const CommandNode*>(sub->base.get())) {
                *name = command->name;
                *low = sub->index.get();
                return true;
            }
        }
        if (const CommandNode* command = dynamic_cast<const CommandNode*>(power->base.get())) {
            *name = command->name;
            return true;
        }
        return false;
    }

    if (const Subscript* sub = dynamic_cast<const Subscript*>(&node)) {
        *low = sub->index.get();
        if (const Power* power = dynamic_cast<const Power*>(sub->base.get())) {
            if (const CommandNode* command = dynamic_cast<const CommandNode*>(power->base.get())) {
                *name = command->name;
                *high = power->exponent.get();
                return true;
            }
        }
        if (const CommandNode* command = dynamic_cast<const CommandNode*>(sub->base.get())) {
            *name = command->name;
            return true;
        }
        return false;
    }

    return false;
}

static inline std::string render_node(const AstNode& node, const RenderContext& ctx) {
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

        const std::string content = group->content ? render_node(*group->content, ctx) : std::string();

        /*
         * Скобки от \left...\right в display-режиме передаются внешнему
         * слою как растяжимый объект: он натягивает их на высоту
         * содержимого (дроби, матрицы, суммы с пределами).
         */
        if (ctx.display && group->stretchy &&
            (group->open == "(" || group->open == "[" || group->open == "|" ||
             group->close == ")" || group->close == "]" || group->close == "|")) {
            return delimiter_marker(group->open, group->close, content);
        }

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

        /*
         * Крупный оператор без пределов в display-режиме всё равно
         * рисуется увеличенным (\sum, \int).
         */
        if (ctx.display && is_limits_operator_name(command->name)) {
            return big_operator_marker(command_symbol(command->name), operator_mode(command->name),
                                       std::string(), std::string());
        }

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
        const std::string argument = command->argument ? render_node(*command->argument, ctx) : std::string();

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
            /*
             * \sqrt[n]{...}: степень корня передаётся дополнительно
             * (U+E096 <степень> U+E097) перед аргументом. Внешний
             * слой рисует индекс над левой частью radical.
             */
            if (command->optional_argument) {
                const RenderContext script_context{false, true};
                const std::string index_html = render_node(*command->optional_argument, script_context);
                return encode_pua_marker(0xE010) + encode_pua_marker(0xE096) + index_html +
                       encode_pua_marker(0xE097) + argument + encode_pua_marker(0xE011);
            }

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
            return "<span class=\"math-op\"> " + axis_operator_marker("=") + " </span>" + render_node(*unary->operand, ctx);
        }
        return axis_operator_marker(std::string(1, unary->operation)) + render_node(*unary->operand, ctx);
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

        const std::string left = render_node(*binary->left, ctx);
        const std::string right = render_node(*binary->right, ctx);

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
            /*
             * Числитель и знаменатель передаются как HTML, без экранирования: внешний слой перечитывает
             * их в мини-документе объекта, где теги <i>, <sub>, <sup> и вложенные маркеры снова обрабатываются штатно.
             *
             * В display-режиме дробь передаётся отдельными маркерами
             * U+E080..U+E082: внешний слой набирает её полным размером,
             * а не уменьшенным inline-размером. Части дроби всегда
             * набираются text-стилем, поэтому display внутри них
             * выключается.
             */
            const RenderContext part_context{false};
            const std::string numerator = render_node(*binary->left, part_context);
            const std::string denominator = render_node(*binary->right, part_context);

            if (ctx.display) {
                return encode_pua_marker(0xE080) + numerator + encode_pua_marker(0xE081) +
                       denominator + encode_pua_marker(0xE082);
            }

            const char16_t frac_begin = 0xE000;
            const char16_t frac_sep = 0xE001;
            const char16_t frac_end = 0xE002;

            return encode_fraction_marker(frac_begin) + numerator + encode_fraction_marker(frac_sep) +
                   denominator + encode_fraction_marker(frac_end);
        }

        /*
         * Неявное умножение.
         *
         * Слитно пишутся \mathrm{d}x, \max(a,b), a\,b; \log x и \sin x, наоборот, сохраняют пробел.
         */
        if (binary->operation == "*") {
            if (is_tight_pair(*binary->left, *binary->right)) return left + right;
            if (ctx.compact) return left + right;
            return left + "<span class=\"math-mul\">&#8239;</span>" + right;
        }

        /*
         * Запятая: разделитель аргументов, а не оператор.
         * Идёт сразу за левым операндом, отделена от него обычным пробелом.
         */
        if (binary->operation == ",") {
            if (ctx.compact) return left + "," + right;
            return left + "<span class=\"math-op\">,</span>&#160;" + right;
        }

        /*
         * Операторы на математической оси (=, +, -) передаются внешнему слою маркерами, чтобы выровнять их
         * по середине x-height. Слэш / сидит на базовой линии и остаётся обычным текстом.
         * В пределах и индексах (compact) пробелы вокруг оператора не ставятся: i=1.
         */
        if (binary->operation == "+" || binary->operation == "-" || binary->operation == "=") {
            if (ctx.compact) return left + axis_operator_marker(binary->operation) + right;
            return left + "<span class=\"math-op\"> " + axis_operator_marker(binary->operation) + " </span>" + right;
        }

        /*
         * Сюда попадают:
         *
         *   /
         *
         * Обычное деление отображается горизонтально, а не таблицей.
         */
        if (ctx.compact) return left + escape_html(binary->operation) + right;
        return left + "<span class=\"math-op\"> " + escape_html(binary->operation) + " </span>" + right;
    }

    /*
     * Степень.
     *
     * Тонкий пробел в начале <sup> отодвигает показатель вправо на ~2px, чтобы он не сливался с курсивной
     * буквой (в Qt HTML нет другого способа задать отступ внутри inline-элемента: padding/margin игнорируются).
     */
    if (dynamic_cast<const Power*>(&node) || dynamic_cast<const Subscript*>(&node)) {
        /*
         * В display-режиме \sum, \int, \lim и подобные операторы
         * передаются внешнему слою целиком вместе с пределами:
         * он рисует крупный глиф и ставит пределы сверху/снизу
         * (у \sum, \lim) или справа (у \int).
         */
        if (ctx.display) {
            std::string name;
            const AstNode* low = nullptr;
            const AstNode* high = nullptr;
            if (extract_scripted_operator(node, &name, &low, &high) && is_limits_operator_name(name)) {
                const RenderContext script_context{false, true};
                const std::string low_html = low ? render_node(*low, script_context) : std::string();
                const std::string high_html = high ? render_node(*high, script_context) : std::string();
                return big_operator_marker(command_symbol(name), operator_mode(name), low_html, high_html);
            }
        }

        /*
         * Пределы, показатели и индексы набираются компактно (без
         * пробелов вокруг операторов: i=1), а сам скрипт передаётся
         * внешнему слою маркером: он рисует его скриптовым размером
         * с плотной посадкой вместо <sup>/<sub>, которые Qt уменьшает
         * до ~0.58 и далеко отрывает от основания.
         */
        const RenderContext script_context{false, true};

        /*
         * Пара «нижний индекс + верхний индекс» у одного основания
         * (a_i^2, \right]_a^b) набирается столбиком: оба скрипта
         * в одном объекте, выровненные по ширине, а не друг за другом.
         */
        {
            const AstNode* base = nullptr;
            const AstNode* low = nullptr;
            const AstNode* high = nullptr;

            if (const Power* power = dynamic_cast<const Power*>(&node)) {
                if (const Subscript* sub = dynamic_cast<const Subscript*>(power->base.get())) {
                    base = sub->base.get();
                    low = sub->index.get();
                    high = power->exponent.get();
                }
            } else if (const Subscript* sub = dynamic_cast<const Subscript*>(&node)) {
                if (const Power* power = dynamic_cast<const Power*>(sub->base.get())) {
                    base = power->base.get();
                    low = sub->index.get();
                    high = power->exponent.get();
                }
            }

            if (base && low && high) {
                const std::string low_html = render_node(*low, script_context);
                const std::string high_html = render_node(*high, script_context);
                return render_node(*base, ctx) + script_pair_marker(low_html, high_html);
            }
        }

        if (const Power* power = dynamic_cast<const Power*>(&node)) {
            return render_node(*power->base, ctx) + script_marker('u',
                   render_node(*power->exponent, script_context));
        }

        const Subscript* subscript = dynamic_cast<const Subscript*>(&node);
        return render_node(*subscript->base, ctx) + script_marker('d',
               render_node(*subscript->index, script_context));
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

static std::string render_formula(const std::string& source, bool display) {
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

    const RenderContext ctx{display};
    std::string rendered;
    for (const AstNodePtr& formula : formulas) {
        if (!formula) return inline_error_html(source, errors);
        rendered += render_node(*formula, ctx);
    }

    return rendered;
}

std::string render_inline_formula(const std::string& source) {
    const std::string rendered = render_formula(source, false);
    if (rendered.find("class=\"math-error\"") != std::string::npos) return rendered;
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
    const std::string content = render_formula(single_line, true);

    if (content.find("class=\"math-error\"") != std::string::npos) {
        std::vector<std::string> errors;
        errors.push_back("Ошибка математической формулы");
        return block_error_html(source, errors);
    }

    /*
     * Отступ сверху/снизу уменьшен до 6px: строка с высоким
     * AlignMiddle-объектом уже резервирует место под выступы
     * (включая лишний descent), и прежние 12px давали большие
     * пустые поля между соседними блочными формулами.
     */
    return std::string("<div class=\"math-block\" style=\"margin:6px 0;text-align:center;\">") + content + "</div>";
}

} // namespace math_ast

