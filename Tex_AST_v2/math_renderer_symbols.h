#ifndef MATH_RENDERER_SYMBOLS_H
#define MATH_RENDERER_SYMBOLS_H

#include "expression_types.h"

#include <string>

namespace math_ast {

/*
 * Кодирование PUA-маркера (U+E000..U+E03F) в UTF-8. Маркеры передаются внешнему слою
 * для inline-объектов \frac, \sqrt, \hat и операторов на математической оси.
 */
std::string encode_pua_marker(char16_t code);

/*
 * Маркерная последовательность U+E040 <символ> U+E041 для оператора на математической оси.
 */
std::string axis_operator_marker(const std::string& operation);

bool is_operator_name(const std::string& name);
bool is_formatting_name(const std::string& name);

/*
 * Крупные операторы (\sum, \int, \bigcup...), интегралы и операторы,
 * у которых в display-режиме пределы ставятся сверху и снизу
 * (\lim, \max, \sup...).
 */
bool is_big_operator_name(const std::string& name);
bool is_integral_operator_name(const std::string& name);
bool is_limits_operator_name(const std::string& name);
bool is_space_command(const std::string& name);

const char* combining_above(const std::string& name);
std::string greek_symbol(const std::string& name);
std::string command_symbol(const std::string& name);
std::string space_command_html(const std::string& name);

/*
 * Кодирование маркера дроби U+E000..U+E002 в UTF-8.
 */
std::string encode_fraction_marker(char16_t code);

} // namespace math_ast

#endif // MATH_RENDERER_SYMBOLS_H