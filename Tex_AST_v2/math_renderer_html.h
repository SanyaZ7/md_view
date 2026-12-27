#ifndef MATH_RENDERER_HTML_H
#define MATH_RENDERER_HTML_H

#include <string>
#include <vector>

namespace math_ast {

/*
 * HTML-утилиты рендерера формул: экранирование, разметка ошибок и шрифтовые обёртки.
 * Реализация — в math_renderer_html.cpp; типы AST здесь не используются.
 */

std::string escape_html(const std::string& value);
std::string join_errors(const std::vector<std::string>& errors);
std::string inline_error_html(const std::string& original, const std::vector<std::string>& errors);
std::string block_error_html(const std::string& original, const std::vector<std::string>& errors);

/* Текст аргумента без курсивных тегов <i>…</i>. */
std::string plain_letters(const std::string& html);

/* Прямой (не курсивный) текст для \text, \mathrm, \operatorname. */
std::string upright_html(const std::string& html);

/* Двухшрифтовые (double-struck) буквы для \mathbb: ℝ, ℕ, ℤ, ℚ, ℂ. */
std::string double_struck(const std::string& letters);

/* Обрезка пробельных символов по краям строки. */
std::string trim(const std::string& value);

} // namespace math_ast

#endif // MATH_RENDERER_HTML_H