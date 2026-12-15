# Демонстрация LaTeX-формул в md_view

Файл-пример для визуальной проверки рендеринга формул.

## 1. Самое простое

Теорема Пифагора: $x^2 + y^2 = z^2$.

Эйнштейн: $E = mc^2$.

Буквы: $\alpha + \beta = \gamma + \delta$.

## 2. Дроби и корни

Кинетическая энергия: $\frac{1}{2}mv^2$.

Скорость падения: $v = \sqrt{2gh}$.

Вложенная дробь:

$$
\frac{1}{\frac{a}{b} + \frac{c}{d}}
$$

## 3. Степени, индексы, суммы

$x_i$, $x^2$, $a_{ij}^{2}$, $\sum x_i$, $\prod x_i$.

$$
\frac{\hbar^2}{2m}
$$

## 4. Греческий алфавит

$\alpha \beta \gamma \delta \pi \theta \lambda \sigma \omega$

$\Gamma \Delta \Theta \Lambda \Sigma \Omega \Psi \psi$

## 5. Физика

Энергия-импульс:

$$
E = \gamma m c^2, \quad \gamma = \frac{1}{\sqrt{1 - v^2/c^2}}
$$

Уравнение Шрёдингера:

$$
\hat{H}\Psi(\mathbf{r}, t) = i\hbar\frac{\partial}{\partial t}\Psi(\mathbf{r}, t)
$$

Оператор: $\hat{H}$, вектор: $\mathbf{r}$, лагранжиан: $\mathcal{L}$.

## 6. Спецсимволы

$\hbar$, $\partial$, $\nabla$, $\cdot$, $\times$, $\pm$, $\infty$, $\prime$, $\perp$, $\parallel$.

## 7. Скобки и модуль

$(a+b)$, $[x-y]$, $\left(\frac{a}{b}\right)$, $|\psi|^2$.

## 8. Что поддерживается дополнительно

Интегралы: $\int x dx$, двойной $\iint$, тройной $\iiint$, контурный $\oint$.

Сравнения: $a \leq b$, $a \geq b$, $a \neq b$, $a \approx b$, $a \equiv b$, $a \sim b$.

Стрелки: $x \to 0$, $a \Rightarrow b$, $a \leftrightarrow b$, $a \mapsto b$.

Множества: $x \in A$, $A \subset B$, $A \cup B$, $A \cap B$, $\emptyset$, $\forall x$, $\exists y$.

Прочее: $\cdots$, $\star$, $\circ$, $\bullet$, $\div$, $\wedge$, $\vee$.

## 9. Текст, пределы, акценты, шрифты

Текст внутри формулы: $\text{скорость}$, $\mathrm{d}x$, $\operatorname{sign}(x)$.

Предел и функции: $\lim_{x \to 0} \frac{\sin x}{x} = 1$, $\log x$, $\ln x$, $\exp x$, $\max(a,b)$.

Числовые множества: $\mathbb{R}$, $\mathbb{N}$, $\mathbb{Z}$, $\mathbb{Q}$, $\mathbb{C}$.

Акценты: $\vec{v}$, $\bar{x}$, $\overline{AB}$, $\tilde{x}$, $\hat{H}$.

Пробелы: $a \quad b \qquad c$, тонкий пробел: $a\,b$.

## 10. Чего пока нет

Матрицы и системы: окружения `\begin{pmatrix}`, `\begin{cases}`, `\begin{matrix}`.

Многострочные выравнивания: `\begin{align}`, `\begin{aligned}`, `\displaystyle`, `\binom{n}{k}`, размеры `\big`/`\Big`.

## 11. Доллар в тексте

`$` без экранирования остаётся текстом, если он не образует корректную формулу:
Цена: $5 и $10 — здесь обе цены видны, формула не создаётся.

Экранированный доллар: \$5 и \$10 — обратная косая черта не выводится.
