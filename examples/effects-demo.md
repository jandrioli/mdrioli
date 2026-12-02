# mdrioli effects demo

A sample that uses every Markdown element and every effect. Run it with the
commands at the bottom of this file.

## Text styles

Plain text, **bold**, *italic*, ***bold italic***, ~~strikethrough~~ and
`inline code`. A [link to the project](https://example.com/mdrioli) and a bare
address: <https://example.com>.

A long paragraph, to show word wrapping at the terminal width. Lorem ipsum
dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt
ut labore et dolore magna aliqua. Ut enim ad minim veniam, quis nostrud
exercitation ullamco laboris nisi ut aliquip ex ea commodo consequat.

---

## Lists

- First item
- Second item
  - Nested item
  - Another nested item
    - Third level
- Third item

1. One
2. Two
3. Three
   1. Three point one
   2. Three point two

- [x] A finished task
- [ ] An open task

## Quote

> A block quote, which can run over several lines and still wrap nicely at
> the width of the terminal.
>
> > A quote inside a quote.

## Code

```c
#include <stdio.h>

int main(void)
{
    printf("hello, terminal\n");
    return 0;
}
```

```sh
mdrioli --gradient README.md
```

## Table

| Effect | Flag | Needs |
|--------|------|-------|
| Gradient on headings | `--gradient` | truecolor looks best |
| Animated colours | `--live` | a real terminal |
| Clear edges | `--no-haze` | with `--live` |
| Plain links | `--no-links` | none |

| Left | Centre | Right |
|:-----|:------:|------:|
| a | b | c |
| longer text | middle | 1234 |

## Unicode

Accents: café, naïve, São Paulo, Zürich. Symbols: → ← ✓ ✗ • … €.
Wide characters: 日本語, 한국어, emoji 🚀 🎨.

## Section 1

Filler text so that this file is longer than one screen. With `--live`, the
first and last three rows fade when there is more to scroll. Scroll with `j`
and `k`, or the arrow keys.

- point 1.1
- point 1.2
- point 1.3

> Quote 1: the gradient hue turns once every ten seconds.

## Section 2

Filler text so that this file is longer than one screen. With `--live`, the
first and last three rows fade when there is more to scroll. Scroll with `j`
and `k`, or the arrow keys.

- point 2.1
- point 2.2
- point 2.3

> Quote 2: the gradient hue turns once every ten seconds.

## Section 3

Filler text so that this file is longer than one screen. With `--live`, the
first and last three rows fade when there is more to scroll. Scroll with `j`
and `k`, or the arrow keys.

- point 3.1
- point 3.2
- point 3.3

> Quote 3: the gradient hue turns once every ten seconds.

## Section 4

Filler text so that this file is longer than one screen. With `--live`, the
first and last three rows fade when there is more to scroll. Scroll with `j`
and `k`, or the arrow keys.

- point 4.1
- point 4.2
- point 4.3

> Quote 4: the gradient hue turns once every ten seconds.

## Section 5

Filler text so that this file is longer than one screen. With `--live`, the
first and last three rows fade when there is more to scroll. Scroll with `j`
and `k`, or the arrow keys.

- point 5.1
- point 5.2
- point 5.3

> Quote 5: the gradient hue turns once every ten seconds.

## Section 6

Filler text so that this file is longer than one screen. With `--live`, the
first and last three rows fade when there is more to scroll. Scroll with `j`
and `k`, or the arrow keys.

- point 6.1
- point 6.2
- point 6.3

> Quote 6: the gradient hue turns once every ten seconds.

## How to see each effect

```sh
mdrioli examples/effects-demo.md                    # plain colours
mdrioli --gradient examples/effects-demo.md         # gradient headings
COLORTERM=truecolor mdrioli --gradient examples/effects-demo.md
mdrioli --live examples/effects-demo.md             # animation and haze
mdrioli --live --no-haze examples/effects-demo.md   # animation, clear edges
mdrioli --no-links examples/effects-demo.md         # no clickable links
mdrioli -s dracula --gradient examples/effects-demo.md
mdrioli -w 60 examples/effects-demo.md              # narrower wrapping
```

In `--live` the keys are those of `less`: `j`/`k` or arrows scroll, space
and `b` page, `/` searches, `F` follows the file like `tail -f`, `q` quits.
Press `h` for every key.
