#include "math_renderer.h"

#include "math_lexer.h"
#include "math_parser.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace math_ast {

/*
 * Private Use Area маркеры (U+E000..U+E03F) кодируются в UTF-8
 * как 0xEE 0x80 (0x80 | (code & 0x3F)). Рендерер передаёт их во
 * внешний слой для inline-объектов \frac, \sqrt, \hat.
 */
static std::string encode_pua_marker(char16_t code)
{
    /*
     * Полное UTF-8-кодирование трёхбайтовой последовательности:
     * раньше средние биты кода терялись, и любой код >= 0xE040
     * превращался в 0xE000 (маркер дроби).
     */
    std::string utf8;
    utf8.push_back(static_cast<char>(0xE0 | (code >> 12)));
    utf8.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
    utf8.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    return utf8;
}

/*
 * Маркеры операторов на математической оси.
 *
 * Глифы =, +, − в шрифтах сидят выше середины x-height, а Qt HTML
 * не поддерживает произвольный vertical-align (проценты и пиксели
 * игнорируются). Поэтому оператор передаётся внешнему слою как
 * PUA-последовательность:
 *
 *   U+E040 <символ> U+E041
 *
 * MarkdownGraphicsView превратит её в inline-объект, который рисует
 * глиф с точным смещением к середине x-height (math axis).
 * Минус заменяется на U+2212 (MINUS SIGN), как в TeX.
 */
static std::string axis_operator_marker(const std::string& operation)
{
    const std::string symbol =
        operation == "-" ? "\xE2\x88\x92" : operation;

    return encode_pua_marker(0xE040) +
           symbol +
           encode_pua_marker(0xE041);
}

/*
 * Имена функций-операторов. Печатаются прямым шрифтом и не
 * отделяются пробелом от своего аргумента: \log x, \max(a,b),
 * \lim_{x \to 0}.
 */
static bool is_operator_name(const std::string& name)
{
    static const char* const kOperatorNames[] = {
        "lim", "limsup", "liminf", "max", "min", "sup",
        "inf", "arg", "deg", "det", "dim", "exp", "gcd",
        "hom", "ker", "lg", "ln", "log", "Pr", "sin",
        "cos", "tan", "cot", "sec", "csc", "arcsin",
        "arccos", "arctan", "sinh", "cosh", "tanh",
        "sign"
    };

    for (const char* candidate : kOperatorNames) {
        if (name == candidate) {
            return true;
        }
    }

    return false;
}

/*
 * Команды форматирования и акценты: их аргумент примыкает к
 * следующему символу без межсимвольного пробела, как в LaTeX
 * (\mathrm{d}x, \mathbb{R}x, \vec{v}w).
 */
static bool is_formatting_name(const std::string& name)
{
    static const char* const kFormattingNames[] = {
        "mathbf", "mathbb", "mathcal", "text", "mathrm",
        "operatorname", "mbox", "textrm", "vec", "bar",
        "overline", "underline", "tilde", "hat", "widehat"
    };

    for (const char* candidate : kFormattingNames) {
        if (name == candidate) {
            return true;
        }
    }

    return false;
}

std::string render_inline_formula(
    const std::string& source
)
{
    const auto escape_html =
        [](const std::string& value) {
            std::string result;
            result.reserve(value.size());

            for (char symbol : value) {
                switch (symbol) {
                    case '&':
                        result += "&amp;";
                        break;
                    case '<':
                        result += "&lt;";
                        break;
                    case '>':
                        result += "&gt;";
                        break;
                    case '"':
                        result += "&quot;";
                        break;
                    case '\'':
                        result += "&#39;";
                        break;
                    default:
                        result.push_back(symbol);
                        break;
                }
            }

            return result;
        };

    const auto join_errors =
        [&escape_html](const std::vector<std::string>& errors) {
            std::string result;

            for (std::size_t i = 0; i < errors.size(); ++i) {
                if (i != 0) {
                    result += "; ";
                }

                result += errors[i];
            }

            return escape_html(result);
        };

    const auto error_html =
        [&escape_html, &join_errors](
            const std::string& original,
            const std::vector<std::string>& errors
        ) {
            std::string title =
                join_errors(errors);

            if (title.empty()) {
                title = "Ошибка математической формулы";
            }

            return std::string(
                       "<span class=\"math-error\" "
                       "title=\""
                   ) +
                   title +
                   "\">" +
                   escape_html(original) +
                   "</span>";
        };

    /*
     * Текст аргумента без курсивных тегов: используется там, где
     * нужно получить «чистые» символы (акценты, прямые шрифты).
     */
    const auto plain_letters =
        [](const std::string& html) {
            std::string result = html;

            const std::string italic_open = "<i>";
            const std::string italic_close = "</i>";

            std::size_t position = 0;

            while ((position = result.find(italic_open, position))
                   != std::string::npos) {
                result.replace(position, italic_open.size(), std::string());
            }

            position = 0;

            while ((position = result.find(italic_close, position))
                   != std::string::npos) {
                result.replace(position, italic_close.size(), std::string());
            }

            return result;
        };

    /*
     * Прямой (не курсивный) текст: используется для \text, \mathrm,
     * \operatorname и имён функций-операторов. Идентификаторы внутри
     * аргумента приходят в виде <i>…</i>, поэтому курсив снимается.
     */
    const auto upright_html =
        [&plain_letters](const std::string& html) {
            return std::string("<span style=\"font-style:normal;\">") +
                   plain_letters(html) +
                   "</span>";
        };

    /*
     * Двухшрифтовые (double-struck) буквы для \mathbb: ℝ, ℕ, ℤ, ℚ, ℂ.
     * Заглавные латинские буквы лежат в блоке U+1D538..U+1D56B, кроме
     * C, H, N, P, Q, R, Z — эти символы определены в Letterlike Symbols.
     */
    const auto double_struck =
        [](const std::string& letters) {
            std::string result;

            for (char letter : letters) {
                switch (letter) {
                    case 'C': result += "\xE2\x84\x82"; continue;
                    case 'H': result += "\xE2\x84\x8D"; continue;
                    case 'N': result += "\xE2\x84\x95"; continue;
                    case 'P': result += "\xE2\x84\x99"; continue;
                    case 'Q': result += "\xE2\x84\x9A"; continue;
                    case 'R': result += "\xE2\x84\x9D"; continue;
                    case 'Z': result += "\xE2\x84\xA4"; continue;
                    default: break;
                }

                if (letter >= 'A' && letter <= 'Z') {
                    const unsigned int code =
                        0x1D538u +
                        static_cast<unsigned int>(letter - 'A');

                    result.push_back(
                        static_cast<char>(0xE0 | (code >> 12)));
                    result.push_back(
                        static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                    result.push_back(
                        static_cast<char>(0x80 | (code & 0x3F)));
                    continue;
                }

                result.push_back(letter);
            }

            return result;
        };

    /*
     * Комбинируемые диакритические знаки для \vec, \bar, \tilde:
     * знак добавляется после аргумента и рисуется над ним.
     */
    const auto combining_above =
        [](const std::string& name) -> const char* {
            if (name == "vec") {
                return "\xE2\x83\x97";        /* U+20D7, стрелка сверху */
            }

            if (name == "bar" || name == "overline") {
                return "\xCC\x85";            /* U+0305, надчёркивание */
            }

            if (name == "underline") {
                return "\xCC\xB2";            /* U+0332, подчёркивание */
            }

            return "\xCC\x83";                /* U+0303, тильда */
        };

    /*
     * Символы, которые lexer/parser передают как GreekSymbol
     * или которые дополнительно используются renderer-ом
     * для команд LaTeX.
     */
    const auto greek_symbol =
        [](const std::string& name) {
            if (name == "alpha") {
                return std::string("α");
            }

            if (name == "beta") {
                return std::string("β");
            }

            if (name == "gamma") {
                return std::string("γ");
            }

            if (name == "delta") {
                return std::string("δ");
            }

            if (name == "pi") {
                return std::string("π");
            }

            if (name == "theta") {
                return std::string("θ");
            }

            if (name == "lambda") {
                return std::string("λ");
            }

            if (name == "sigma") {
                return std::string("σ");
            }

            if (name == "omega") {
                return std::string("ω");
            }

            if (name == "Gamma") {
                return std::string("Γ");
            }

            if (name == "Delta") {
                return std::string("Δ");
            }

            if (name == "Theta") {
                return std::string("Θ");
            }

            if (name == "Lambda") {
                return std::string("Λ");
            }

            if (name == "Sigma") {
                return std::string("Σ");
            }

            if (name == "Omega") {
                return std::string("Ω");
            }

            if (name == "Psi") {
                return std::string("Ψ");
            }

            if (name == "psi") {
                return std::string("ψ");
            }

            if (name == "hbar") {
                return std::string("ℏ");
            }

            if (name == "partial") {
                return std::string("∂");
            }

            if (name == "nabla") {
                return std::string("∇");
            }

            if (name == "varepsilon") {
                return std::string("ε");
            }

            if (name == "mu") {
                return std::string("μ");
            }

            if (name == "nu") {
                return std::string("ν");
            }

            if (name == "kappa") {
                return std::string("κ");
            }

            if (name == "xi") {
                return std::string("ξ");
            }

            if (name == "Xi") {
                return std::string("Ξ");
            }

            if (name == "rho") {
                return std::string("ρ");
            }

            if (name == "varrho") {
                return std::string("ϱ");
            }

            if (name == "Rho") {
                return std::string("Ρ");
            }

            if (name == "tau") {
                return std::string("τ");
            }

            if (name == "upsilon") {
                return std::string("υ");
            }

            if (name == "Upsilon") {
                return std::string("Υ");
            }

            if (name == "phi") {
                return std::string("φ");
            }

            if (name == "varphi") {
                return std::string("ϕ");
            }

            if (name == "Phi") {
                return std::string("Φ");
            }

            if (name == "chi") {
                return std::string("χ");
            }

            if (name == "epsilon") {
                return std::string("ε");
            }

            if (name == "zeta") {
                return std::string("ζ");
            }

            if (name == "eta") {
                return std::string("η");
            }

            if (name == "iota") {
                return std::string("ι");
            }

            return std::string();
        };

    /*
     * Команды, которые являются одиночными символами
     * и не имеют аргументов.
     */
    const auto command_symbol =
        [&greek_symbol](const std::string& name) {
            if (name == "cdot") {
                return std::string("·");
            }

            if (name == "times") {
                return std::string("×");
            }

            if (name == "pm") {
                return std::string("±");
            }

            if (name == "infty") {
                return std::string("∞");
            }

            /*
             * Крупные операторы.
             */
            if (name == "sum") {
                return std::string("∑");
            }

            if (name == "prod") {
                return std::string("∏");
            }

            if (name == "coprod") {
                return std::string("∐");
            }

            if (name == "int") {
                return std::string("∫");
            }

            if (name == "iint") {
                return std::string("∬");
            }

            if (name == "iiint") {
                return std::string("∭");
            }

            if (name == "oint") {
                return std::string("∮");
            }

            if (name == "bigcup") {
                return std::string("⋃");
            }

            if (name == "bigcap") {
                return std::string("⋂");
            }

            if (name == "uplus") {
                return std::string("⊎");
            }

            /*
             * Отношения и стрелки.
             */
            if (name == "leq") {
                return std::string("≤");
            }

            if (name == "le") {
                return std::string("≤");
            }

            if (name == "geq") {
                return std::string("≥");
            }

            if (name == "ge") {
                return std::string("≥");
            }

            if (name == "neq") {
                return std::string("≠");
            }

            if (name == "ne") {
                return std::string("≠");
            }

            if (name == "approx") {
                return std::string("≈");
            }

            if (name == "equiv") {
                return std::string("≡");
            }

            if (name == "propto") {
                return std::string("∝");
            }

            if (name == "sim") {
                return std::string("∼");
            }

            if (name == "simeq") {
                return std::string("≃");
            }

            if (name == "cong") {
                return std::string("≅");
            }

            if (name == "in") {
                return std::string("∈");
            }

            if (name == "notin") {
                return std::string("∉");
            }

            if (name == "ni") {
                return std::string("∋");
            }

            if (name == "subset") {
                return std::string("⊂");
            }

            if (name == "subseteq") {
                return std::string("⊆");
            }

            if (name == "supset") {
                return std::string("⊃");
            }

            if (name == "supseteq") {
                return std::string("⊇");
            }

            if (name == "cup") {
                return std::string("∪");
            }

            if (name == "cap") {
                return std::string("∩");
            }

            if (name == "setminus") {
                return std::string("∖");
            }

            if (name == "emptyset") {
                return std::string("∅");
            }

            if (name == "varnothing") {
                return std::string("∅");
            }

            if (name == "rightarrow") {
                return std::string("→");
            }

            if (name == "to") {
                return std::string("→");
            }

            if (name == "longrightarrow") {
                return std::string("→");
            }

            if (name == "leftarrow") {
                return std::string("←");
            }

            if (name == "leftrightarrow") {
                return std::string("↔");
            }

            if (name == "Leftrightarrow") {
                return std::string("⇔");
            }

            if (name == "Rightarrow") {
                return std::string("⇒");
            }

            if (name == "Leftarrow") {
                return std::string("⇐");
            }

            if (name == "mapsto") {
                return std::string("↦");
            }

            /*
             * Логика и прочие символы.
             */
            if (name == "forall") {
                return std::string("∀");
            }

            if (name == "exists") {
                return std::string("∃");
            }

            if (name == "nexists") {
                return std::string("∄");
            }

            if (name == "neg") {
                return std::string("¬");
            }

            if (name == "lnot") {
                return std::string("¬");
            }

            if (name == "wedge") {
                return std::string("∧");
            }

            if (name == "land") {
                return std::string("∧");
            }

            if (name == "vee") {
                return std::string("∨");
            }

            if (name == "lor") {
                return std::string("∨");
            }

            if (name == "oplus") {
                return std::string("⊕");
            }

            if (name == "ominus") {
                return std::string("⊖");
            }

            if (name == "otimes") {
                return std::string("⊗");
            }

            if (name == "div") {
                return std::string("÷");
            }

            if (name == "ast") {
                return std::string("∗");
            }

            if (name == "star") {
                return std::string("⋆");
            }

            if (name == "circ") {
                return std::string("∘");
            }

            if (name == "bullet") {
                return std::string("∙");
            }

            if (name == "degree") {
                return std::string("°");
            }

            if (name == "prime") {
                return std::string("′");
            }

            if (name == "angle") {
                return std::string("∠");
            }

            if (name == "perp") {
                return std::string("⊥");
            }

            if (name == "parallel") {
                return std::string("∥");
            }

            if (name == "ldots") {
                return std::string("…");
            }

            if (name == "cdots") {
                return std::string("⋯");
            }

            if (name == "vdots") {
                return std::string("⋮");
            }

            if (name == "ddots") {
                return std::string("⋱");
            }

            if (name == "dots") {
                return std::string("…");
            }

            if (name == "ell") {
                return std::string("ℓ");
            }

            if (name == "hslash") {
                return std::string("ℏ");
            }

            if (name == "aleph") {
                return std::string("ℵ");
            }

            if (name == "Re") {
                return std::string("ℜ");
            }

            if (name == "Im") {
                return std::string("ℑ");
            }

            if (name == "wp") {
                return std::string("℘");
            }

            /*
             * Функции-операторы печатаются прямым шрифтом, как в LaTeX:
             * \lim, \sin, \log, \det, ... Пределы и индексы у них
             * остаются подстрочными/надстрочными.
             */
            if (is_operator_name(name)) {
                return name;
            }

            const std::string symbol =
                greek_symbol(name);

            return symbol;
        };

    /*
     * Команды пробелов: \, \; \: \! \quad \qquad.
     *
     * Ширина задаётся сущностями &nbsp;, а не символами
     * U+2009/U+2003: QTextDocument не отрисует глиф, которого нет
     * в шрифте, и такой пробел просто исчезнет. Поэтому эти команды
     * возвращаются как готовый HTML и не проходят через
     * escape_html(). \! (отрицательный пробел) в HTML не выразим —
     * он даёт пустую строку.
     */
    const auto is_space_command =
        [](const std::string& name) {
            return name == "," || name == ";" || name == ":" ||
                   name == "!" || name == "quad" || name == "qquad";
        };

    const auto space_command_html =
        [](const std::string& name) {
            if (name == "," || name == ";" || name == ":") {
                return std::string("&#8201;");
            }

            if (name == "!") {
                return std::string();
            }

            if (name == "quad") {
                return std::string("&#160;&#160;&#160;");
            }

            return std::string(
                       "&#160;&#160;&#160;&#160;&#160;&#160;");
        };

    /*
     * True, если «правый край» выражения — команда пробела.
     *
     * Цепочка `a \quad b \quad c` разбирается как
     * `*((a, \quad), b), \quad), c`, поэтому проверка идёт по
     * правым операндам вложенного неявного умножения.
     */
    std::function<bool(const AstNode&)> ends_with_space_command;

    ends_with_space_command =
        [&](const AstNode& node) -> bool {
            if (const CommandNode* command =
                    dynamic_cast<const CommandNode*>(&node)) {
                return is_space_command(command->name);
            }

            if (const BinaryOperation* binary =
                    dynamic_cast<const BinaryOperation*>(&node)) {
                return binary->operation == "*" &&
                       binary->right &&
                       ends_with_space_command(*binary->right);
            }

            return false;
        };

    /*
     * Пара операндов неявного умножения, которая пишется слитно,
     * без межсимвольного пробела:
     *
     *   \mathrm{d}x, \mathbb{R}x, \text{...}x   — форматирование
     *   \max(a,b), \operatorname{sign}(x)       — функция перед "("
     *   a\,b, a \quad b                         — команда пробела
     *
     * \log x и \sin x, наоборот, остаются с пробелом: это имя
     * функции и отдельный аргумент.
     */
    const auto is_tight_pair =
        [&is_space_command, &ends_with_space_command](
            const AstNode& left_node,
            const AstNode& right_node) {
            if (const CommandWithArgument* command =
                    dynamic_cast<const CommandWithArgument*>(
                        &left_node)) {
                return is_formatting_name(command->name);
            }

            if (const CommandNode* command =
                    dynamic_cast<const CommandNode*>(&right_node)) {
                return is_space_command(command->name);
            }

            if (ends_with_space_command(left_node)) {
                return true;
            }

            if (const CommandNode* command =
                    dynamic_cast<const CommandNode*>(&left_node)) {
                if (!is_operator_name(command->name)) {
                    return false;
                }

                const Group* group =
                    dynamic_cast<const Group*>(&right_node);

                return group != nullptr &&
                       group->open == "(";
            }

            return false;
        };

    std::function<std::string(const AstNode&)> render_node;

    render_node =
        [&](
            const AstNode& node
        ) -> std::string {
            /*
             * Число.
             */
            if (const Number* number =
                    dynamic_cast<const Number*>(&node)) {
                return escape_html(number->value);
            }

            /*
             * Обычный идентификатор.
             *
             * Теперь \hat и \mathbf сюда не попадают:
             * для них parser создаёт CommandWithArgument.
             */
            if (const Identifier* identifier =
                    dynamic_cast<const Identifier*>(&node)) {
                return std::string("<i>") +
                       escape_html(identifier->name) +
                       "</i>";
            }

            /*
             * Греческий символ или специальный символ,
             * представленный узлом GreekSymbol.
             */
            if (const GreekSymbol* greek =
                    dynamic_cast<const GreekSymbol*>(&node)) {
                const std::string symbol =
                    greek_symbol(greek->name);

                if (!symbol.empty()) {
                    return escape_html(symbol);
                }

                return escape_html(
                    std::string("\\") +
                    greek->name
                );
            }

            /*
             * Группировка в скобках.
             *
             * Скобки сохраняются как обычный текст вокруг
             * содержимого, чтобы они не терялись при выводе
             * (например, \Psi(\mathbf{r}, t)).
             */
            if (const Group* group =
                    dynamic_cast<const Group*>(&node)) {
                const std::string content =
                    group->content
                        ? render_node(*group->content)
                        : std::string();

                return escape_html(group->open) +
                       content +
                       escape_html(group->close);
            }

            /*
             * Команда без аргументов:
             *
             *   \gamma
             *   \varepsilon
             *   \cdot
             *   \mu
             */
            if (const CommandNode* command =
                    dynamic_cast<const CommandNode*>(&node)) {
                /*
                 * Команды пробелов отдают готовый HTML, поэтому
                 * экранирование к ним не применяется.
                 */
                if (is_space_command(command->name)) {
                    return space_command_html(command->name);
                }

                const std::string symbol =
                    command_symbol(command->name);

                if (!symbol.empty()) {
                    return escape_html(symbol);
                }

                /*
                 * Неизвестная команда без аргумента: печатаем её имя
                 * прямым шрифтом, без обратной косой черты, чтобы в
                 * предпросмотре не появлялось «\foo».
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
            if (const CommandWithArgument* command =
                    dynamic_cast<const CommandWithArgument*>(&node)) {
                const std::string& name =
                    command->name;

                const std::string argument =
                    command->argument
                        ? render_node(*command->argument)
                        : std::string();

               if (name == "hat") {
                    /*
                     * \hat передаётся внешнему слою как маркерная
                     * последовательность PUA (U+E020..U+E021).
                     * MarkdownGraphicsView превратит её в inline-
                     * объект, который рисует circumflex точно над
                     * аргументом (QTextDocument игнорирует CSS-
                     * позиционирование, поэтому прежний вариант с
                     * position:absolute давал смещение шапки).
                     *
                     * Аргумент не экранируется: внешний слой
                     * перечитывает его как HTML в мини-документе
                     * (FractionObject::makePartDocument), поэтому
                     * экранирование показывало бы «<i>H</i>» literal.
                     */
                    return encode_pua_marker(0xE020) +
                           argument +
                           encode_pua_marker(0xE021);
                }

if (name == "mathbf") {
    /*
     * Сохраняем математический курсив и добавляем жирность.
     */
    return std::string(
               "<span style=\"font-weight:bold;"
               "font-style:italic;\">"
           ) +
           argument +
           "</span>";
}

                if (name == "sqrt") {
                    /*
                     * \sqrt передаётся внешнему слою как маркерная
                     * последовательность PUA (U+E010..U+E011).
                     * MarkdownGraphicsView превратит её в inline-
                     * объект, который рисует radical слева и полную
                     * надчёркивающую черту (vinculum) над всем
                     * подкорренным выражением.
                     */
                    return encode_pua_marker(0xE010) +
                           argument +
                           encode_pua_marker(0xE011);
                }

                if (name == "mathcal") {
                    return std::string(
                               "<span class=\"math-cal\">"
                           ) +
                           argument +
                           "</span>";
                }

                /*
                 * Текст и прямые шрифты внутри формулы:
                 * \text{…}, \mathrm{…}, \operatorname{…}, \mbox{…},
                 * \textrm{…} — выводятся прямым шрифтом без курсива.
                 */
                if (name == "text" || name == "mathrm" ||
                    name == "operatorname" || name == "mbox" ||
                    name == "textrm") {
                    return upright_html(argument);
                }

                /*
                 * \mathbb{R} — двухшрифтовые буквы (ℝ, ℕ, ℤ, ℚ, ℂ).
                 * Берём исходное имя из AST, чтобы заменить именно
                 * буквы, а не готовую HTML-разметку.
                 */
                if (name == "mathbb") {
                    if (command->argument) {
                        if (const Identifier* identifier =
                                dynamic_cast<const Identifier*>(
                                    command->argument.get())) {
                            return escape_html(
                                double_struck(identifier->name));
                        }
                    }

                    return escape_html(
                        double_struck(argument));
                }

                /*
                 * \overline{...} передаётся внешнему слою как маркерная
                 * последовательность PUA (U+E050..U+E051). Внешний слой
                 * рисует черту по всей ширине аргумента inline-объектом.
                 * Комбинируемый U+0305 не подходит: он ставится только
                 * над последним символом.
                 */
                if (name == "overline") {
                    return encode_pua_marker(0xE050) +
                           argument +
                           encode_pua_marker(0xE051);
                }

                /*
                 * Акценты: \vec{v}, \bar{x}, \tilde{x},
                 * \underline{x}. Знак добавляется комбинируемым
                 * символом сразу после аргумента.
                 */
                if (name == "vec" || name == "bar" ||
                    name == "underline" ||
                    name == "tilde" || name == "widehat") {
                    return std::string("<i>") +
                           plain_letters(argument) +
                           combining_above(name) +
                           "</i>";
                }

                /*
                 * Неизвестная команда с аргументом: показываем только
                 * аргумент прямым шрифтом, чтобы в предпросмотре не
                 * появлялось «\foo{…}».
                 */
                return upright_html(argument);
            }

            /*
             * Унарный плюс или минус.
             */
            if (const UnaryOperation* unary =
                    dynamic_cast<const UnaryOperation*>(&node)) {
                return axis_operator_marker(
                           std::string(1, unary->operation)) +
                       render_node(*unary->operand);
            }

            /*
             * Бинарные операции.
             */
            if (const BinaryOperation* binary =
                    dynamic_cast<const BinaryOperation*>(&node)) {
                const std::string left =
                    render_node(*binary->left);

                const std::string right =
                    render_node(*binary->right);

                /*
                 * ВАЖНО:
                 *
                 * "frac" создаётся parser-ом только для:
                 *
                 *   \frac{a}{b}
                 *
                 * Обычный оператор "/" сюда не попадает
                 * и отображается как обычный inline-оператор.
                 */
                if (binary->operation == "frac") {
                    /*
                     * QTextDocument игнорирует display:inline-table,
                     * поэтому любая <table> разбивает строку.
                     *
                     * Дробь передаётся во внешний слой как маркерный
                     * токен из символов Private Use Area:
                     *
                     *   U+E000 <числитель> U+E001 <знаменатель> U+E002
                     *
                     * Числитель и знаменатель HTML-экранируются, чтобы
                     * QTextDocument не применил их теги (<i>, <sup>) к
                     * символам токена, а сохранил как литеральный текст.
                     * MarkdownGraphicsView извлечёт их и отрисует дробь
                     * inline-объектом (QTextObjectInterface), который
                     * не вызывает переноса строки.
                     */
                    const char16_t frac_begin = 0xE000;
                    const char16_t frac_sep   = 0xE001;
                    const char16_t frac_end   = 0xE002;

                    const auto encode_marker =
                        [](char16_t code) {
                            /*
                             * Кодовые точки U+E000..U+E002 кодируются
                             * в UTF-8 как 0xEE 0x80 0xNN.
                             */
                            std::string utf8;
                            utf8.push_back(
                                static_cast<char>(0xEE));
                            utf8.push_back(
                                static_cast<char>(0x80));
                            utf8.push_back(
                                static_cast<char>(
                                    0x80 | (code & 0x3F)));
                            return utf8;
                        };

                    /*
                     * Числитель и знаменатель передаются как HTML,
                     * без экранирования: внешний слой перечитывает
                     * их в мини-документе объекта, где теги <i>,
                     * <sub>, <sup> и вложенные маркеры снова
                     * обрабатываются штатно.
                     */
                    return encode_marker(frac_begin) +
                           left +
                           encode_marker(frac_sep) +
                           right +
                           encode_marker(frac_end);
                }
                /*
                 * Неявное умножение.
                 *
                 * Слитно пишутся \mathrm{d}x, \max(a,b), a\,b;
                 * \log x и \sin x, наоборот, сохраняют пробел.
                 */
                if (binary->operation == "*") {
                    if (is_tight_pair(*binary->left,
                                      *binary->right)) {
                        return left + right;
                    }

                    return left +
                           "<span "
                           "class=\"math-mul\">"
                           "&#8239;"
                           "</span>" +
                           right;
                }

                /*
                 * Запятая: разделитель аргументов, а не оператор.
                 * Идёт сразу за левым операндом, отделена от него
                 * обычным пробелом.
                 */
                if (binary->operation == ",") {
                    return left +
                           "<span class=\"math-op\">,</span> " +
                           right;
                }

                /*
                 * Операторы на математической оси (=, +, -)
                 * передаются внешнему слою маркерами, чтобы
                 * выровнять их по середине x-height. Слэш / сидит
                 * на базовой линии и остаётся обычным текстом.
                 */
                if (binary->operation == "+" ||
                    binary->operation == "-" ||
                    binary->operation == "=") {
                    return left +
                           "<span class=\"math-op\"> " +
                           axis_operator_marker(binary->operation) +
                           " </span>" +
                           right;
                }

                /*
                 * Сюда попадают:
                 *
                 *   /
                 *
                 * Обычное деление отображается горизонтально,
                 * а не таблицей.
                 */
                return left +
                       "<span class=\"math-op\"> " +
                       escape_html(binary->operation) +
                       " </span>" +
                       right;
            }

            /*
             * Степень.
             *
             * Тонкий пробел в начале <sup> отодвигает показатель
             * вправо на ~2px, чтобы он не сливался с курсивной
             * буквой (в Qt HTML нет другого способа задать отступ
             * внутри inline-элемента: padding/margin игнорируются).
             */
            if (const Power* power =
                    dynamic_cast<const Power*>(&node)) {
                return render_node(*power->base) +
                       "<sup>&#8201;" +
                       render_node(*power->exponent) +
                       "</sup>";
            }

            /*
             * Нижний индекс.
             */
            if (const Subscript* subscript =
                    dynamic_cast<const Subscript*>(&node)) {
                return render_node(*subscript->base) +
                       "<sub>" +
                       render_node(*subscript->index) +
                       "</sub>";
            }

            return escape_html(
                node.to_string()
            );
        };

    /*
     * Lexer ожидает математические delimiters.
     * Поэтому исходную inline-формулу оборачиваем
     * в одиночные долларовые delimiters.
     */
    const std::string wrapped =
        std::string("$") +
        source +
        "$";

    Lexer lexer(wrapped);

    const std::vector<Token> tokens =
        lexer.run();

    Parser parser(tokens);

    const std::vector<AstNodePtr> formulas =
        parser.parse_document();

    std::vector<std::string> errors =
        lexer.get_errors();

    const std::vector<std::string>& parser_errors =
        parser.get_errors();

    errors.insert(
        errors.end(),
        parser_errors.begin(),
        parser_errors.end()
    );

    if (!errors.empty() ||
        formulas.empty()) {
        return error_html(
            source,
            errors
        );
    }

    std::string rendered;

    for (const AstNodePtr& formula : formulas) {
        if (!formula) {
            return error_html(
                source,
                errors
            );
        }

        rendered += render_node(*formula);
    }

    return std::string(
               "<span class=\"math-inline\" "
               "style=\"white-space:nowrap;\">"
           ) +
           rendered +
           "</span>";
}

std::string render_block_formula(
    const std::string& source
)
{
    const auto escape_html =
        [](const std::string& value) {
            std::string result;
            result.reserve(value.size());

            for (char symbol : value) {
                switch (symbol) {
                    case '&':
                        result += "&amp;";
                        break;
                    case '<':
                        result += "&lt;";
                        break;
                    case '>':
                        result += "&gt;";
                        break;
                    case '"':
                        result += "&quot;";
                        break;
                    case '\'':
                        result += "&#39;";
                        break;
                    default:
                        result.push_back(symbol);
                        break;
                }
            }

            return result;
        };

    const auto error_html =
        [&escape_html](
            const std::string& original,
            const std::vector<std::string>& errors
        ) {
            std::string title;

            for (std::size_t i = 0; i < errors.size(); ++i) {
                if (i != 0) {
                    title += "; ";
                }

                title += errors[i];
            }

            if (title.empty()) {
                title = "Ошибка математической формулы";
            }

            return std::string(
                       "<div class=\"math-error\" "
                       "title=\""
                   ) +
                   escape_html(title) +
                   "\" "
                   "style=\"margin:12px 0;\">"
                   +
                   escape_html(original) +
                   "</div>";
        };

    const auto trim =
        [](const std::string& value) {
            std::size_t begin = 0;
            std::size_t end = value.size();

            while (begin < end &&
                   (value[begin] == ' ' ||
                    value[begin] == '\t' ||
                    value[begin] == '\r' ||
                    value[begin] == '\n')) {
                ++begin;
            }

            while (end > begin &&
                   (value[end - 1] == ' ' ||
                    value[end - 1] == '\t' ||
                    value[end - 1] == '\r' ||
                    value[end - 1] == '\n')) {
                --end;
            }

            return value.substr(begin, end - begin);
        };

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
    if (formula.size() >= 4 &&
        formula.compare(0, 2, "$$") == 0 &&
        formula.compare(formula.size() - 2, 2, "$$") == 0) {
        formula = formula.substr(
            2,
            formula.size() - 4
        );
    } else if (
        formula.size() >= 4 &&
        formula.compare(0, 2, "\\[") == 0 &&
        formula.compare(formula.size() - 2, 2, "\\]") == 0
    ) {
        formula = formula.substr(
            2,
            formula.size() - 4
        );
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
        const bool is_space =
            symbol == ' ' ||
            symbol == '\t' ||
            symbol == '\r' ||
            symbol == '\n';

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

    const std::string inline_result =
        render_inline_formula(single_line);

    if (inline_result.find("class=\"math-error\"") !=
        std::string::npos) {
        std::vector<std::string> errors;
        errors.push_back("Ошибка математической формулы");

        return error_html(source, errors);
    }

    const std::size_t content_start =
        inline_result.find('>');

    const std::size_t content_end =
        inline_result.rfind("</span>");

    if (content_start == std::string::npos ||
        content_end == std::string::npos ||
        content_end <= content_start) {
        return std::string(
                   "<div class=\"math-block\" "
                   "style=\"margin:12px 0;"
                   "text-align:center;\">"
               ) +
               inline_result +
               "</div>";
    }

    const std::string content =
        inline_result.substr(
            content_start + 1,
            content_end - content_start - 1
        );

    return std::string(
               "<div class=\"math-block\" "
               "style=\"margin:12px 0;"
               "text-align:center;\">"
           ) +
           content +
           "</div>";
}

} // namespace math_ast

