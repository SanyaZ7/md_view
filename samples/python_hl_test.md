# Тест подсветки Python в Markdown

Пример блока кода с аннотацией `python`:

```python
import os
import sys
from typing import List, Optional


CONSTANT_VALUE = 42
PI = 3.14159


class SampleClass:
    """A sample class for testing."""

    def __init__(self, name: str, value: int = 0):
        self.name = name
        self.value = value

    @property
    def doubled(self) -> int:
        return self.value * 2

    def greet(self) -> str:
        return f"Hello, {self.name}!"


def process(items: List[str]) -> Optional[str]:
    """Process a list of items."""
    result = None
    for item in items:
        if item is not None and len(item) > 0:
            result = item.upper()
            break
    return result


async def fetch_data(url: str) -> bytes:
    async with session.get(url) as response:
        return await response.read()


if __name__ == "__main__":
    print(process(["a", "b", "c"]))
```

## Короткий пример

```python
def factorial(n: int) -> int:
    if n <= 1:
        return 1
    return n * factorial(n - 1)
```

## Без аннотации языка (должно быть без подсветки)

```
print("no highlighting")
```