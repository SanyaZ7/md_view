#include "math_renderer_symbols.h"

#include <string>

namespace math_ast {

/*
 * Private Use Area маркеры (U+E000..U+E03F) кодируются в UTF-8 как 0xEE 0x80 (0x80 | (code & 0x3F)).
 * Рендерер передаёт их во внешний слой для inline-объектов \frac, \sqrt, \hat.
 */
std::string encode_pua_marker(char16_t code) {
    /*
     * Полное UTF-8-кодирование трёхбайтовой последовательности: раньше средние биты кода терялись,
     * и любой код >= 0xE040 превращался в 0xE000 (маркер дроби).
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
 * Глифы =, +, − в шрифтах сидят выше середины x-height, а Qt HTML не поддерживает произвольный vertical-align
 * (проценты и пиксели игнорируются). Поэтому оператор передаётся внешнему слою как PUA-последовательность:
 *
 *   U+E040 <символ> U+E041
 *
 * MarkdownGraphicsView превратит её в inline-объект, который рисует глиф с точным смещением к середине x-height
 * (math axis). Минус заменяется на U+2212 (MINUS SIGN), как в TeX.
 */
std::string axis_operator_marker(const std::string& operation) {
    const std::string symbol = operation == "-" ? "\xE2\x88\x92" : operation;
    return encode_pua_marker(0xE040) + symbol + encode_pua_marker(0xE041);
}

/*
 * Имена функций-операторов. Печатаются прямым шрифтом и не отделяются пробелом от своего аргумента:
 * \log x, \max(a,b), \lim_{x \to 0}.
 */
bool is_operator_name(const std::string& name) {
    static const char* const kOperatorNames[] = {
        "lim", "limsup", "liminf", "max", "min", "sup", "inf", "arg", "deg", "det", "dim", "exp", "gcd", "hom", "ker", "lg",
        "ln", "log", "Pr", "sin", "cos", "tan", "cot", "sec", "csc", "arcsin", "arccos", "arctan", "sinh", "cosh", "tanh", "sign"
    };

    for (const char* candidate : kOperatorNames) {
        if (name == candidate) return true;
    }
    return false;
}

/*
 * Крупные операторы, глиф которых в display-режиме увеличивается.
 */
bool is_big_operator_name(const std::string& name) {
    static const char* const kNames[] = {
        "sum", "prod", "coprod", "bigcup", "bigcap", "uplus",
        "int", "iint", "iiint", "oint"
    };

    for (const char* candidate : kNames) {
        if (name == candidate) return true;
    }
    return false;
}

/*
 * Интегралы: у них даже в display-режиме пределы остаются справа
 * (верхний и нижний индекс), а не над и под знаком.
 */
bool is_integral_operator_name(const std::string& name) {
    return name == "int" || name == "iint" || name == "iiint" || name == "oint";
}

/*
 * Операторы, у которых в display-режиме пределы ставятся сверху и
 * снизу: крупные операторы и \lim-подобные имена функций.
 */
bool is_limits_operator_name(const std::string& name) {
    if (is_big_operator_name(name)) return true;

    static const char* const kNames[] = {
        "lim", "limsup", "liminf", "max", "min", "sup", "inf", "det", "gcd", "Pr"
    };

    for (const char* candidate : kNames) {
        if (name == candidate) return true;
    }
    return false;
}

/*
 * Команды форматирования и акценты: их аргумент примыкает к следующему символу без межсимвольного пробела, как в LaTeX
 * (\mathrm{d}x, \mathbb{R}x, \vec{v}w).
 */
bool is_formatting_name(const std::string& name) {
    static const char* const kFormattingNames[] = {
        "mathbf", "mathbb", "mathcal", "text", "mathrm", "operatorname", "mbox", "textrm", "vec", "bar",
        "overline", "underline", "tilde", "hat", "widehat"
    };

    for (const char* candidate : kFormattingNames) {
        if (name == candidate) return true;
    }
    return false;
}

/*
 * Комбинируемые диакритические знаки для \vec, \bar, \tilde: знак добавляется после аргумента и рисуется над ним.
 */
const char* combining_above(const std::string& name) {
    if (name == "vec") return "\xE2\x83\x97";                 /* U+20D7, стрелка сверху */
    if (name == "bar" || name == "overline") return "\xCC\x85"; /* U+0305, надчёркивание */
    if (name == "underline") return "\xCC\xB2";                /* U+0332, подчёркивание */
    return "\xCC\x83";                                        /* U+0303, тильда */
}

/*
 * Символы, которые lexer/parser передают как GreekSymbol или которые дополнительно используются renderer-ом для команд LaTeX.
 */
std::string greek_symbol(const std::string& name) {
    if (name == "alpha")      return "α";
    if (name == "beta")       return "β";
    if (name == "gamma")      return "γ";
    if (name == "delta")      return "δ";
    if (name == "pi")         return "π";
    if (name == "theta")      return "θ";
    if (name == "lambda")     return "λ";
    if (name == "sigma")      return "σ";
    if (name == "omega")      return "ω";
    if (name == "Gamma")      return "Γ";
    if (name == "Delta")      return "Δ";
    if (name == "Theta")      return "Θ";
    if (name == "Lambda")     return "Λ";
    if (name == "Sigma")      return "Σ";
    if (name == "Omega")      return "Ω";
    if (name == "Psi")        return "Ψ";
    if (name == "psi")        return "ψ";
    if (name == "hbar")       return "ℏ";
    if (name == "partial")    return "∂";
    if (name == "nabla")      return "∇";
    if (name == "varepsilon") return "ε";
    if (name == "mu")         return "μ";
    if (name == "nu")         return "ν";
    if (name == "kappa")      return "κ";
    if (name == "xi")         return "ξ";
    if (name == "Xi")         return "Ξ";
    if (name == "rho")        return "ρ";
    if (name == "varrho")     return "ϱ";
    if (name == "Rho")        return "Ρ";
    if (name == "tau")        return "τ";
    if (name == "upsilon")    return "υ";
    if (name == "Upsilon")    return "Υ";
    if (name == "phi")        return "φ";
    if (name == "varphi")     return "ϕ";
    if (name == "Phi")        return "Φ";
    if (name == "chi")        return "χ";
    if (name == "epsilon")    return "ε";
    if (name == "zeta")       return "ζ";
    if (name == "eta")        return "η";
    if (name == "iota")       return "ι";
    return std::string();
}

/*
 * Команды, которые являются одиночными символами и не имеют аргументов.
 */
std::string command_symbol(const std::string& name) {
    if (name == "{") return "{";
    if (name == "}") return "}";
    if (name == "cdot")  return "·";
    if (name == "times") return "×";
    if (name == "pm")    return "±";
    if (name == "infty") return "∞";

    /*
     * Крупные операторы.
     */
    if (name == "sum")    return "∑";
    if (name == "prod")   return "∏";
    if (name == "coprod") return "∐";
    if (name == "int")    return "∫";
    if (name == "iint")   return "∬";
    if (name == "iiint")  return "∭";
    if (name == "oint")   return "∮";
    if (name == "bigcup") return "⋃";
    if (name == "bigcap") return "⋂";
    if (name == "uplus")  return "⊎";

    /*
     * Отношения и стрелки.
     */
    if (name == "leq")            return "≤";
    if (name == "le")             return "≤";
    if (name == "geq")            return "≥";
    if (name == "ge")             return "≥";
    if (name == "neq")            return "≠";
    if (name == "ne")             return "≠";
    if (name == "approx")         return "≈";
    if (name == "equiv")          return "≡";
    if (name == "propto")         return "∝";
    if (name == "sim")            return "∼";
    if (name == "simeq")          return "≃";
    if (name == "cong")           return "≅";
    if (name == "in")             return "∈";
    if (name == "notin")          return "∉";
    if (name == "ni")             return "∋";
    if (name == "subset")         return "⊂";
    if (name == "subseteq")       return "⊆";
    if (name == "supset")         return "⊃";
    if (name == "supseteq")       return "⊇";
    if (name == "cup")            return "∪";
    if (name == "cap")            return "∩";
    if (name == "setminus")       return "∖";
    if (name == "emptyset")       return "∅";
    if (name == "varnothing")     return "∅";
    if (name == "rightarrow")     return "→";
    if (name == "to")             return "→";
    if (name == "longrightarrow") return "→";
    if (name == "leftarrow")      return "←";
    if (name == "leftrightarrow") return "↔";
    if (name == "Leftrightarrow") return "⇔";
    if (name == "Rightarrow")     return "⇒";
    if (name == "Leftarrow")      return "⇐";
    if (name == "mapsto")         return "↦";

    /*
     * Логика и прочие символы.
     */
    if (name == "forall")   return "∀";
    if (name == "exists")   return "∃";
    if (name == "nexists")  return "∄";
    if (name == "neg")      return "¬";
    if (name == "lnot")     return "¬";
    if (name == "wedge")    return "∧";
    if (name == "land")     return "∧";
    if (name == "vee")      return "∨";
    if (name == "lor")      return "∨";
    if (name == "oplus")    return "⊕";
    if (name == "ominus")   return "⊖";
    if (name == "otimes")   return "⊗";
    if (name == "div")      return "÷";
    if (name == "ast")      return "∗";
    if (name == "star")     return "⋆";
    if (name == "circ")     return "∘";
    if (name == "bullet")   return "∙";
    if (name == "degree")   return "°";
    if (name == "prime")    return "′";
    if (name == "angle")    return "∠";
    if (name == "perp")     return "⊥";
    if (name == "parallel") return "∥";
    if (name == "ldots")    return "…";
    if (name == "cdots")    return "⋯";
    if (name == "vdots")    return "⋮";
    if (name == "ddots")    return "⋱";
    if (name == "dots")     return "…";
    if (name == "ell")      return "ℓ";
    if (name == "hslash")   return "ℏ";
    if (name == "aleph")    return "ℵ";
    if (name == "Re")       return "ℜ";
    if (name == "Im")       return "ℑ";
    if (name == "wp")       return "℘";

    /*
     * Функции-операторы печатаются прямым шрифтом, как в LaTeX: \lim, \sin, \log, \det, ...
     * Пределы и индексы у них остаются подстрочными/надстрочными.
     */
    if (is_operator_name(name)) return name;
    return greek_symbol(name);
}

/*
 * Команды пробелов: \, \; \: \! \quad \qquad.
 *
 * Ширина задаётся сущностями &nbsp;, а не символами U+2009/U+2003: QTextDocument не отрисует глиф, которого нет в шрифте,
 * и такой пробел просто исчезнет. Поэтому эти команды возвращаются как готовый HTML и не проходят через escape_html().
 * \! (отрицательный пробел) в HTML не выразим — он даёт пустую строку.
 */
bool is_space_command(const std::string& name) {
    return name == "," || name == ";" || name == ":" || name == "!" || name == "quad" || name == "qquad";
}

std::string space_command_html(const std::string& name) {
    if (name == "," || name == ";" || name == ":") return "&#8201;";
    if (name == "!") return std::string();
    if (name == "quad") return "&#160;&#160;&#160;";
    return "&#160;&#160;&#160;&#160;&#160;&#160;";
}

std::string encode_fraction_marker(char16_t code) {
    /*
     * Кодовые точки U+E000..U+E002 кодируются в UTF-8 как 0xEE 0x80 0xNN.
     */
    std::string utf8;
    utf8.push_back(static_cast<char>(0xEE));
    utf8.push_back(static_cast<char>(0x80));
    utf8.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    return utf8;
}

} // namespace math_ast