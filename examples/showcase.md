# mdrioli

*Markdown, rendered in your terminal.* Small, fast, written in C11.

## Text

**Bold**, *italic*, ***both***, ~~struck out~~, `inline code`, and
[links you can click](https://example.com/mdrioli).

## Lists

- [x] Every glow style: dark, light, dracula, pink, tokyo-night
- [x] Gradient headings and a live, animated view
- [ ] Your next document

1. Render it
2. Scroll it like `less`
3. Search it with `/`

## Quote

> Every byte of a hostile file is cleaned before it reaches your terminal.
>
> > Quotes nest, too.

## Code

```c
#include <stdio.h>

int main(void)
{
    puts("hello, terminal");
    return 0;
}
```

## Table

| Flag | What it does | Default |
|:-----|:-------------|:-------:|
| `-s` | Pick a style | auto |
| `-w` | Wrap width | terminal |
| `--gradient` | Colour the headings | off |
| `--live` | Animate, scroll, search | off |

## Unicode

Accents: café, naïve, São Paulo, Zürich. Symbols: → ✓ • … €.
Wide characters line up: 日本語, 한국어.

---

Press `h` in `--live` for every key.
