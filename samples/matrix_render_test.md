### 1. Матрицы (Matrices)

**Обычные матрицы с разным обрамлением:**
$$
A = \begin{pmatrix} a_{11} & a_{12} \\ a_{21} & a_{22} \end{pmatrix}, \quad 
B = \begin{bmatrix} 1 & 0 \\ 0 & 1 \end{bmatrix}, \quad 
C = \begin{vmatrix} \cos \theta & -\sin \theta \\ \sin \theta & \cos \theta \end{vmatrix}
$$

**Большие матрицы с многоточиями (проверка интервалов и отступов):**
$$
M = \begin{pmatrix}
a_{11} & a_{12} & a_{13} & \dots & a_{1n} \\
a_{21} & a_{22} & a_{23} & \dots & a_{2n} \\
a_{31} & a_{32} & a_{33} & \dots & a_{3n} \\
\vdots & \vdots & \vdots & \ddots & \vdots \\
a_{m1} & a_{m2} & a_{m3} & \dots & a_{mn}
\end{pmatrix}
$$

**Блочная матрица (самый сложный тест для рендеринга):**
$$
\mathcal{M} = \left[ \begin{array}{c|c}
A & B \\
\hline
C & D
\end{array} \right] = 
\begin{bmatrix}
a_{11} & \dots & a_{1k} & b_{11} & \dots & b_{1l} \\
\vdots & \ddots & \vdots & \vdots & \ddots & \vdots \\
a_{k1} & \dots & a_{kk} & b_{k1} & \dots & b_{kl} \\
\hline
c_{11} & \dots & c_{1m} & d_{11} & \dots & d_{1l} \\
\vdots & \ddots & \vdots & \vdots & \ddots & \vdots \\
c_{m1} & \dots & c_{mm} & d_{m1} & \dots & d_{ml}
\end{bmatrix}
$$

---

### 2. Системы уравнений (Systems of Equations)

**Линейная система (проверка `cases` и выравнивания):**
$$
\begin{cases}
2x + 3y - z = 1 \\
x - y + 2z = 5 \\
3x + 2y + z = 0
\end{cases}
$$

**Нелинейная система (проверка индексов, степеней и спецсимволов):**
$$
\begin{cases}
x^2 + y^2 = R^2 \\
e^{x-y} \cdot \sin(z) = \alpha \\
\sqrt{x^2 + z^2} = \ln(y)
\end{cases}
$$

**Система с параметрами и длинными выражениями (проверка `aligned`):**
$$
\left\{
\begin{aligned}
a_{11}x_1 + a_{12}x_2 + a_{13}x_3 &= b_1 \\
a_{21}x_1 + a_{22}x_2 + a_{23}x_3 &= b_2 \\
a_{31}x_1 + a_{32}x_2 + a_{33}x_3 &= b_3
\end{aligned}
\right.
$$

---

### 3. Комбинированные сложные примеры

**Уравнение с определителем и матрицей (проверка вложенности):**
$$
\det \begin{pmatrix} 
\frac{\partial f}{\partial x} & \frac{\partial f}{\partial y} \\ 
\frac{\partial g}{\partial x} & \frac{\partial g}{\partial y} 
\end{pmatrix} = 0
$$

**Спектральное уравнение (матрица + корни):**
$$
\det(A - \lambda I) = \begin{vmatrix}
a_{11} - \lambda & a_{12} \\
a_{21} & a_{22} - \lambda
\end{vmatrix} = \lambda^2 - \text{tr}(A)\lambda + \det(A) = 0
$$