# Тест рендеринга LaTeX

Этот файл предназначен для проверки корректности отображения математических формул.

## 1. Внутристрочные формулы (Inline)
Это пример формулы внутри текста: $E = mc^2$. 
Также можно использовать греческие буквы: $\alpha, \beta, \gamma, \Delta, \Omega$.
И сложные выражения: $\frac{-b \pm \sqrt{D}}{2a}$.

---

## 2. Пределы (Limits)
Проверка отображения пределов (в блочном режиме):

$$\lim_{x \to 0} \frac{\sin(x)}{x} = 1$$

$$\lim_{n \to \infty} \left(1 + \frac{1}{n}\right)^n = e$$

$$\lim_{x \to a^+} f(x) = L$$

---

## 3. Векторы (Vectors)
Проверка различных типов векторов:

**Столбец (Column vector):**
$$\mathbf{v} = \begin{pmatrix} x_1 \\ x_2 \\ x_3 \end{pmatrix}$$

**Строка (Row vector):**
$$\vec{u} = [u_1, u_2, u_3]$$

**Жирный шрифт (Bold vectors):**
$$\mathbf{a} = \begin{bmatrix} 1 \\ 0 \end{bmatrix}, \quad \mathbf{b} = \begin{bmatrix} 0 \\ 1 \end{bmatrix}$$

---

## 4. Матрицы (Matrices)
Проверка различных типов скобок:

**Квадратные скобки (bmatrix):**
$$A = \begin{bmatrix} 
a_{11} & a_{12} & a_{13} \\ 
a_{21} & a_{22} & a_{23} \\ 
a_{31} & a_{32} & a_{33} 
\end{bmatrix}$$

**Круглые скобки (pmatrix):**
$$B = \begin{pmatrix} 
1 & 0 \\ 
0 & 1 
\end{pmatrix}$$

**Определитель (vmatrix):**
$$\det(M) = \begin{vmatrix} 
a & b \\ 
c & d 
\end{vmatrix} = ad - bc$$

**Матрица с многоточиями (dots):**
$$M = \begin{bmatrix} 
a_{11} & \cdots & a_{1n} \\ 
\vdots & \ddots & \vdots \\ 
a_{m1} & \cdots & a_{mn} 
\end{bmatrix}$$

---

## 5. Суммы и Интегралы (Sums & Integrals)

**Сумма:**
$$\sum_{i=1}^{n} i^2 = \frac{n(n+1)(2n+1)}{6}$$

**Интеграл:**
$$\int_{a}^{b} x^2 \, dx = \left[ \frac{x^3}{3} \right]_a^b$$

**Двойной интеграл:**
$$\iint_D f(x, y) \, dA$$

---

## 6. Системы уравнений (Systems of Equations)

$$
\begin{cases} 
2x + 3y = 5 \\ 
x - y = 2 \\ 
z = 0 
\end{cases}
$$

---

## 7. Сложные выражения (Complex Expressions)

**Дробь с дробью:**
$$\frac{\frac{a}{b}}{\frac{c}{d}} = \frac{ad}{bc}$$

**Корни и степени:**
$$
\sqrt[n]{x^m + y^m} = \sqrt[3]{x^3 + y^3}
$$

**Логарифмы:**
$$\log_{a}(x) = \frac{\ln(x)}{\ln(a)}$$
