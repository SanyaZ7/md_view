#include "math_renderer_html.h"

namespace math_ast {

std::string escape_html(const std::string& value) {
    std::string result;
    result.reserve(value.size());
    for (char symbol : value) {
        switch (symbol) {
        case '&':  result += "&amp;";  break;
        case '<':  result += "&lt;";   break;
        case '>':  result += "&gt;";   break;
        case '"':  result += "&quot;"; break;
        case '\'': result += "&#39;";  break;
        default:   result.push_back(symbol); break;
        }
    }
    return result;
}

std::string join_errors(const std::vector<std::string>& errors) {
    std::string result;
    for (std::size_t i = 0; i < errors.size(); ++i) {
        if (i != 0) result += "; ";
        result += errors[i];
    }
    return escape_html(result);
}

std::string inline_error_html(const std::string& original, const std::vector<std::string>& errors) {
    std::string title = join_errors(errors);
    if (title.empty()) title = "Ошибка математической формулы";
    return std::string("<span class=\"math-error\" title=\"") + title + "\">" + escape_html(original) + "</span>";
}

/*
 * Текст аргумента без курсивных тегов: используется там, где нужно получить «чистые» символы (акценты, прямые шрифты).
 */
std::string plain_letters(const std::string& html) {
    std::string result = html;
    const std::string italic_open = "<i>";
    const std::string italic_close = "</i>";
    std::size_t position = 0;

    while ((position = result.find(italic_open, position)) != std::string::npos) {
        result.replace(position, italic_open.size(), std::string());
    }

    position = 0;
    while ((position = result.find(italic_close, position)) != std::string::npos) {
        result.replace(position, italic_close.size(), std::string());
    }

    return result;
}

/*
 * Прямой (не курсивный) текст: используется для \text, \mathrm, \operatorname и имён функций-операторов.
 * Идентификаторы внутри аргумента приходят в виде <i>…</i>, поэтому курсив снимается.
 */
std::string upright_html(const std::string& html) {
    return std::string("<span style=\"font-style:normal;\">") + plain_letters(html) + "</span>";
}

/*
 * Двухшрифтовые (double-struck) буквы для \mathbb: ℝ, ℕ, ℤ, ℚ, ℂ.
 * Заглавные латинские буквы лежат в блоке U+1D538..U+1D56B, кроме C, H, N, P, Q, R, Z — эти символы определены в Letterlike Symbols.
 */
std::string double_struck(const std::string& letters) {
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
            const unsigned int code = 0x1D538u + static_cast<unsigned int>(letter - 'A');
            result.push_back(static_cast<char>(0xE0 | (code >> 12)));
            result.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (code & 0x3F)));
            continue;
        }

        result.push_back(letter);
    }
    return result;
}

std::string block_error_html(const std::string& original, const std::vector<std::string>& errors) {
    std::string title;
    for (std::size_t i = 0; i < errors.size(); ++i) {
        if (i != 0) title += "; ";
        title += errors[i];
    }
    if (title.empty()) title = "Ошибка математической формулы";
    return std::string("<div class=\"math-error\" title=\"") + escape_html(title) + "\" style=\"margin:12px 0;\">" +
           escape_html(original) + "</div>";
}

std::string trim(const std::string& value) {
    std::size_t begin = 0;
    std::size_t end = value.size();
    while (begin < end && (value[begin] == ' ' || value[begin] == '\t' || value[begin] == '\r' || value[begin] == '\n')) ++begin;
    while (end > begin && (value[end - 1] == ' ' || value[end - 1] == '\t' || value[end - 1] == '\r' || value[end - 1] == '\n')) --end;
    return value.substr(begin, end - begin);
}

} // namespace math_ast