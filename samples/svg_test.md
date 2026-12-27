# Тест SVG-рендеринга

## Inline SVG-изображение

Картинка по относительному пути (резолвится от папки md-файла):

![Логотип](test_asset.svg)

Картинка по абсолютному пути:

![Абсолютный путь](/home/alex/workspace/md_view/test_asset.svg)

Несуществующий файл (fallback-размер 2×pixelSize):

![Отсутствует](no_such_file.svg)

## Блок ```svg

Простой SVG:

```svg
<svg xmlns="http://www.w3.org/2000/svg" width="200" height="100">
  <rect x="10" y="10" width="80" height="80" fill="#4a90d9" rx="10"/>
  <circle cx="140" cy="50" r="40" fill="#d94a4a"/>
  <text x="100" y="55" text-anchor="middle" font-size="16" fill="white">SVG</text>
</svg>
```

SVG с градиентом:

```svg
<svg xmlns="http://www.w3.org/2000/svg" width="300" height="120">
  <defs>
    <linearGradient id="grad1" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" style="stop-color:#4a90d9;stop-opacity:1" />
      <stop offset="100%" style="stop-color:#a855f7;stop-opacity:1" />
    </linearGradient>
  </defs>
  <rect x="0" y="0" width="300" height="120" fill="url(#grad1)" rx="8"/>
  <text x="150" y="65" text-anchor="middle" font-size="20" fill="white" font-weight="bold">Градиент</text>
</svg>
```

## SVG в списке

- Простой круг:

```svg
<svg xmlns="http://www.w3.org/2000/svg" width="60" height="60">
  <circle cx="30" cy="30" r="25" fill="#22c55e"/>
</svg>
```

- Квадрат:

```svg
<svg xmlns="http://www.w3.org/2000/svg" width="60" height="60">
  <rect x="5" y="5" width="50" height="50" fill="#f59e0b" rx="6"/>
</svg>
```

## SVG шире вьюпорта

Большой SVG для проверки масштабирования:

```svg
<svg xmlns="http://www.w3.org/2000/svg" width="1200" height="80">
  <rect x="0" y="0" width="200" height="80" fill="#ef4444"/>
  <rect x="200" y="0" width="200" height="80" fill="#f97316"/>
  <rect x="400" y="0" width="200" height="80" fill="#eab308"/>
  <rect x="600" y="0" width="200" height="80" fill="#22c55e"/>
  <rect x="800" y="0" width="200" height="80" fill="#3b82f6"/>
  <rect x="1000" y="0" width="200" height="80" fill="#8b5cf6"/>
</svg>
```
