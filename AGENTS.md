## Project Overview

**md_view** is a Qt/C++ desktop application for viewing and editing Markdown files with:

- Syntax-highlighted source editor with line numbers
- Rendered Markdown preview using `QGraphicsTextItem`
- LaTeX math formula rendering, inline `$...$` and block `$$...$$`
- Scrollable code blocks with copy buttons
- Synchronized scrolling between source editor and preview

---

## Application Sources

Application sources are grouped into three folders by subsystem: `app/` (window shell), `markdown/` (preview subsystem), and `math/` (math inline objects). All application headers are included by short name (`#include "settings.h"`); the folders are added to `target_include_directories` in `CMakeLists.txt`, so no include paths need editing when moving files between them.

### `app/` — window shell, tabs, settings, search

| File | Purpose |
|------|---------|
| `main.cpp` | Application entry point. Creates `QApplication` and `MainWindow`. |
| `mainwindow.h` / `mainwindow.cpp` | Main window: tab management, open/save/close files, settings dialog, math render-params application (`applyMathRenderParams()`), and status bar. |
| `editorwidget.h` / `editorwidget.cpp` | Composite widget containing `CodeEditor` (source) and `MarkdownGraphicsView` (preview) in a `QStackedWidget`. Handles render-mode switching, scroll synchronization, and reparsing on text changes. |
| `settings.h` / `settings.cpp` | `Settings` struct (line numbers, word wrap, code-block height limit, math render params). Loads and saves settings via `QSettings` INI file; unknown/missing keys fall back to the defaults from `math::RenderParams`. |
| `settingsdialog.h` / `settingsdialog.cpp` | Modal dialog for editing settings. Also hosts a nested `MathRenderDialog` (an «Отображение формул…» button) and persists its result into `m_mathRender` on `Accepted`. |
| `MathRenderDialog.h` / `MathRenderDialog.cpp` / `MathRenderDialog.ui` | «Вид → Отображение формул…» dialog for live-tuning the implicit LaTeX render parameters (`math::RenderParams`: script scale, fraction parts, matrix paddings). Values are applied immediately so the result is visible in the preview pane; on cancel the params are restored to what they were before opening. `rebuildPreview()` is the single point of preview rebuild (HTML → handlers → objects); any new code that wants to refresh a preview must call it instead of re-assembling that sequence. |
| `SearchPanel.h` / `SearchPanel.cpp` / `SearchPanel.ui` | Find panel shown in a `QDockWidget` (toggled by `Ctrl+F` from `MainWindow`). Multi-level fuzzy search over the source `QPlainTextEdit`: exact, case-folded, whitespace-equivalent, lookalike Cyrillic↔Latin, dash-equivalent, and full dash-as-space normalization. Results are grouped by the strictest matching level in a `QListWidget` and highlighted in the editor via `QTextEdit::ExtraSelection`. `setEditor()` rebinds the panel to the active tab's editor. |
| `OpenDirectoryDialog.h` / `OpenDirectoryDialog.cpp` / `OpenDirectoryDialog.ui` | Custom «File → Open directory…» dialog (not `QFileDialog`). Recursively scans the chosen root, lists every file type actually present (extensions plus the two extension-less categories «text» / «binary») with per-row «Show» and «Date» checkboxes, a separate «Folders» row, and a display-style combo. Returns the path, selected categories, date categories, folder flags, and style. |
| `DirectoryTreeWidget.h` / `DirectoryTreeWidget.cpp` | Non-widget helper: static `buildText()` renders a directory tree in three styles (`Flat`, `Tree`, `TreeOutput`), files before folders at every level, with optional per-category and per-folder modification dates aligned in one column. Also hosts `looksBinaryFile()`, the 8 KiB heuristic that splits extension-less files into text and binary. The resulting text is inserted into a standard `EditorWidget` tab by `MainWindow::openDirectory()`. |

### `markdown/` — Markdown preview subsystem

| File | Purpose |
|------|---------|
| `MarkdownGraphicsView.h` / `MarkdownGraphicsView.cpp` | Preview widget. Coordinates rendering, owns the `QGraphicsScene` and `QGraphicsTextItem`, updates scene geometry, handles resize and context-menu events, and activates embedded code editors. |
| `MarkdownHtmlRenderer.h` / `MarkdownHtmlRenderer.cpp` | Converts `MarkdownNode` trees to HTML. Handles inline and block elements, lists, tables, code-block marker generation, and source-line candidate normalization. |
| `MarkdownSvgObject.h` / `MarkdownSvgObject.cpp` | Qt inline text object for SVG images. `MarkdownSvgObjects::registerHandler()` / `installObjects()` replace `U+E030 <source> U+E031` marker sequences (emitted by `MarkdownHtmlRenderer` for `.svg` links and ```svg fences) with inline objects. A source starting with `<` is rendered as inline SVG, otherwise it is treated as a file path resolved against the Markdown file's directory. Rasterized pixmaps are cached and clamped to the document text width. |
| `MarkdownCodeBlocks.h` / `MarkdownCodeBlocks.cpp` | Implements code-block support for `MarkdownGraphicsView`: copy buttons, scrollable code editors, placeholder block heights, and code-widget height calculation. |
| `CodeBlockEditor.h` / `CodeBlockEditor.cpp` | `QPlainTextEdit` used for long code blocks. Handles activation, focus, and routing wheel events between the code editor and preview. |
| `CodeHighlighter.h` / `CodeHighlighter.cpp` | `QSyntaxHighlighter` for supported languages, backed by `libhighlight`. Tokenizes the whole document with tree-sitter and maps UTF-8 byte offsets to `QString` positions, including UTF-16 surrogate pairs. Explicitly applies `Noto Color Emoji` to emoji code points when available. Used by `CodeEditor` (by file extension) and `CodeBlockEditor` (by fence info string). |
| `FontUtils.h` | Shared code-font construction. Keeps the monospace editor font and configures Qt 6.8+ fallback families (`Noto Color Emoji`, `Noto Emoji`, `Symbola`, `DejaVu Sans`) while remaining source-compatible with older Qt versions. |
| `HighlightHtml.h` / `HighlightHtml.cpp` | Renders highlighted code as `<span>` HTML for the preview's `<pre>` blocks, using `highlight::ColorScheme`. |
| `MarkdownSourceNavigation.cpp` | Implements `MarkdownGraphicsView` source-line anchor construction, scrolling to a source line, and finding the source line at the current preview scroll position. The methods are declared in `MarkdownGraphicsView.h`. |

### `math/` — math inline objects

| File | Purpose |
|------|---------|
| `MarkdownMathObjects.h` / `MarkdownMathObjects.cpp` | Public facade: declares the inline-object classes (`FractionObject`, `SqrtObject`, `HatObject`, `OverlineObject`, `OperatorObject`, `MatrixObject`, `BigOperatorObject`, `DelimiterObject`, `ScriptObject`) and implements `registerHandlers()` / `installObjects()`. `installObjects()` is built on `math::scanRanges()` (single-pass marker scanner, implemented here) and replaces PUA marker sequences with inline objects. |
| `MathSupport.h` / `MathSupport.cpp` | Shared math infrastructure: the fixed PUA marker protocol (`U+E000…U+E095`, values must not change), `Kind` enum (nine kinds: Frac, Sqrt, Hat, Operator, Overline, Matrix, BigOp, Delimiter, Script), object type ids (`objectTypeId()`), format property keys (`math::prop::*`), the global render-parameter struct `RenderParams` with `renderParams()` / `bumpRenderParamsVersion()` / `renderParamsVersion()`, pixmap/size caches (`drawCached()`, `cachedSize()` — cache keys are prefixed with the params version so a bump invalidates them), font/metrics helpers (`resolveBaseFont()`, `middleAlignedHeight/Baseline()`), HTML fragment extraction, one-shot part measurement (`measurePart()`), and the mini-document factory `minidoc::{scaledFont, create, paint}`. |
| `MathInlineObjects.cpp` | Method implementations of all nine inline-object classes declared in `MarkdownMathObjects.h`. File-local geometry helpers: `FracGeom`/`fractionGeometry()` (fractions), `HatGeometry`, `BigOpGeometry`, `DelimGeometry`/`measureDelimiter()`, `ScriptGeometry`. Cache-key formats (`"frac|"`, `"sqrt-size|"`, `"matrix|"`, …) are part of the runtime contract and must not change. |
| `MatrixLayout.h` / `MatrixLayout.cpp` | Matrix/system layout subsystem: geometry constants, `MatrixCell`, `MatrixLayout` struct, environment-name detection, delimiter selection, cell mini-document building (`buildLayout()`), cached layouts (`layoutFor()`, cleared at ≥1024 entries; cache keys include the render-params version) and glyph delimiters (`drawDelimiter()`). |

### Rendering flow

1. `EditorWidget` parses source Markdown using `MarkdownParser`.
2. It passes the resulting `MarkdownNode` tree to `MarkdownGraphicsView::setDocument()`.
3. `MarkdownGraphicsView` asks `MarkdownUtils::blocks_to_html()` to produce HTML and sets it on a `QGraphicsTextItem`. Code blocks with a supported language are highlighted into `<span>`s by `HighlightHtml`.
4. `MarkdownMathObjects` installs Qt inline objects for math marker sequences in the text document; `MarkdownSvgObject` does the same for SVG marker sequences.
5. The code-block support creates copy buttons and, when configured, scrollable code-editor overlays (highlighted by `CodeHighlighter`).
6. `MarkdownSourceNavigation.cpp` maps preview positions to source lines and back.

### Notes for changes

- Keep `MarkdownGraphicsView` as the coordinator for the preview. Put Markdown-to-HTML conversion in `markdown/MarkdownHtmlRenderer`, math inline-object classes in `math/MathInlineObjects.cpp` (facade and marker scanner in `math/MarkdownMathObjects.cpp`, shared infrastructure in `math/MathSupport.*`, matrix layout in `math/MatrixLayout.*`), code-block behavior in `markdown/MarkdownCodeBlocks`, and source-navigation method definitions in `markdown/MarkdownSourceNavigation.cpp`.
- Math render parameters live in the single global `math::renderParams()` (`math::RenderParams`). Change them only through `MathRenderDialog` / settings; after a change call `math::bumpRenderParamsVersion()` so cached pixmaps/layouts and cache keys are invalidated. Any new code that wants to refresh a preview must go through `MathRenderDialog::rebuildPreview()`, not re-assemble the «setHtml → handlers → objects» sequence itself.
- The PUA marker protocol (`U+E000…U+E095`) is shared between `Tex_AST_v2` (emits markers) and `math/` (consumes them). Marker values are a runtime contract: never renumber existing ones; add new ranges at the end in both places.
- `MarkdownCodeBlocks.cpp` and `MarkdownSourceNavigation.cpp` define methods declared in `MarkdownGraphicsView.h`; they are separate implementation files, not separate manager classes.
- `MarkdownMathObjects.h` contains the `Q_OBJECT` declarations for the math object classes. Let Qt `AUTOMOC` process the header. Do not add a manual `#include "*.moc"` for these classes.
- When adding or moving application source files, update the `PROJECT_SOURCES` list in `CMakeLists.txt` (paths are relative to the project root: `app/...`, `markdown/...`, `math/...`). Do not edit generated files under `build/`; they are recreated by CMake and Qt's build steps.
- `md_lexer_v2/MarkdownNode.h` carries `language` (the fence info string, e.g. `cpp`). `MarkdownHtmlRenderer` forwards it in `CodeBlockInfo` so both the `<pre>` HTML and `CodeBlockEditor` can pick a grammar.

---

## Scripts and Configuration

| File | Purpose |
|------|---------|
| `run.sh` | Wrapper that launches `md_view` from the project root. Picks a build directory (`BUILD_TYPE`, default `Release_min_size`; e.g. `Release_min_size_qt5` for a Qt 5 build), checks required packages (Mesa/swrast, `glxinfo`, Noto Color Emoji and Noto CJK fonts, Qt libraries), detects Wayland/X11 and GPU availability, sets `QT_QPA_PLATFORM`, software-rendering and `LD_LIBRARY_PATH` variables, then `exec`s the binary. Flags: `--build <type>`, `--list-builds`, `--force-software`, `--no-check`, and `-- <args>` to pass arguments through. |
| `packer.sh` | Builds a portable Linux distribution: copies the binary plus the project's own libraries (`md_lexer_v2`, `Tex_AST_v2`, `highlight`; tree-sitter is statically linked into `libhighlight.so`) into `dist/`, sets `$ORIGIN`-relative RPATH via `patchelf` (falls back to generating `launch.sh` with `LD_LIBRARY_PATH`), writes `README.txt` and packs `md_view-<build>-<date>.tar.gz`. The Qt version expected from the host system follows the build directory being packed. `./packer.sh clean` removes `dist/` and the archives. |
| `.clang-format` | Formatting rules for the C++ sources: LLVM base, 120-column limit, 4-space indent, attached braces, argument/parameter bin-packing enabled, and `SortIncludes: Never` (include order is preserved). |
| `README.md` | User-facing project documentation: feature list, usage, and a description of `run.sh` / `packer.sh` and `build/Release_min_size/setup_mdview.sh` (registers the `Release_min_size` build as the default handler for `.md` files). |
| `CMakeLists.txt` | Qt/CMake build definition of the application (`PROJECT_SOURCES` with `app/`, `markdown/`, `math/` paths, include directories for those folders, `HIGHLIGHT_DIR`, `AUTOMOC`). Uses Qt 6 by default; `-DFORCE_QT5=ON` builds against Qt 5 instead (the sources stay compatible with both). |

---

## Sample and Test Documents

Files in `samples/` are manual visual test fixtures for the renderer; they are opened in the application and inspected by hand. Paths below are relative to `samples/`.

| File | Purpose |
|------|---------|
| `sample.md` | Minimal mixed document: text with inline and block math plus a code block. |
| `latex_demo.md` | Visual demo of LaTeX formula rendering (basic expressions, Greek letters, theorems). |
| `math_support_test.md` | Coverage of inline math support: subscripts, implicit multiplication, brackets. |
| `matrix_render_test.md` | Matrix, array and system rendering with different delimiters and large matrices with `\cdots`. |
| `markdown_render_test.md` | Markdown parser/renderer checks: soft breaks, headings, lists, tables, emphasis. |
| `python_hl_test.md` / `python_hl_test.py` | Python syntax highlighting checks inside a fenced `python` code block (and the same code as a standalone file). |
| `svg_test.md` | SVG rendering checks: relative and absolute image paths and inline SVG. |
| `формулы_лагуна.md` | Real-world document with dense math formulas, used as a rendering stress test. |
| `test_latex.md` | Broad LaTeX rendering check: inline formulas, limits (`\lim`), sums/integrals with scripts, fractions, Greek letters. |
| `test_asset.svg` | Image asset referenced by `svg_test.md`. |

---

## `md_lexer_v2/` — Markdown Parser Library

A standalone C++ library with no Qt dependency that parses Markdown into a tree of `MarkdownNode` structs.

| File | Purpose |
|------|---------|
| `MarkdownNode.h` | Core data structures: `NodeType` enum, `Alignment` enum, `MarkdownNode` struct, and `LexerResult` struct. |
| `CommonUtils.h` / `CommonUtils.cpp` | Low-level text utilities: line-end finding, blank-line detection, leading-space counting, and common-indent removal. |
| `Lexers.h` / `Lexers.cpp` | Inline and block lexer implementations. Inline support includes code, image, link, bold, italic, strikethrough, and inline math. Block support includes headings, fenced code, quotes, horizontal rules, lists, tables, and math blocks. Each lexer exposes `try_consume(buffer, position) → LexerResult`. |
| `MarkdownParser.h` / `MarkdownParser.cpp` | Orchestrates lexers. `parse()` splits text into blocks, `parse_blocks()` dispatches to block lexers, and `parse_inline()` dispatches to inline lexers. Also handles nested lists, table cells, and fenced-Markdown recursion. |
| `main.cpp` | CLI test harness: reads a `.md` file and prints the parsed tree to stdout. |

### When to open which file

- **Adding a Markdown element** → `Lexers.h` / `Lexers.cpp` (add a lexer), `MarkdownParser.cpp` (register it in `parse_inline` or `parse_blocks`), and `MarkdownNode.h` (add a `NodeType` if needed).
- **Fixing parsing logic** → `MarkdownParser.cpp`.
- **Fixing detection of a specific element** → the corresponding lexer in `Lexers.cpp`.
- **Understanding the AST shape** → `MarkdownNode.h`.

---

## `Tex_AST_v2/` — LaTeX Math Formula Parser & Renderer

A standalone library with no Qt dependency that lexes, parses, and renders LaTeX math formulas to HTML.

| File | Purpose |
|------|---------|
| `expression_types.h` | AST node definitions: `TokenKind` enum, `Token` struct, and AST node classes such as `Number`, `Identifier`, `GreekSymbol`, `CommandNode`, `CommandWithArgument`, `UnaryOperation`, `BinaryOperation`, `Power`, `Subscript`, `Group`, and `MatrixEnvironment`. |
| `math_lexer.h` / `math_lexer.cpp` | Lexes LaTeX source into a token stream. Handles math-mode delimiters (`$`, `$$`, `\(`, `\[`), numbers, identifiers, Greek letters, and LaTeX commands. |
| `math_parser.h` / `math_parser.cpp` | Recursive-descent parser. Builds an AST from tokens. Supports relations, addition, multiplication, unary and postfix operations, `\frac`, `\hat`, `\mathbf`, `\sqrt`, `\mathcal`, parentheses, brackets, absolute-value bars, sub/superscripts, and matrix environments (`\begin{matrix}…`). |
| `math_renderer.h` / `math_renderer.cpp` | Renders the AST to HTML. Contains the node-walking core (`render_node`, matrix environments, big-operator/limits markers for display mode) and the public API: `render_inline_formula()` handles inline formulas and `render_block_formula()` handles block formulas. The output may include marker sequences consumed by the Qt preview's math-object layer. |
| `math_renderer_symbols.h` / `.cpp` | Symbol tables and PUA markers shared by the renderer: `encode_pua_marker`, `axis_operator_marker`, operator/big-operator/limits-operator name predicates (`is_operator_name()`, `is_big_operator_name()`, `is_limits_operator_name()`), formatting/space-command name predicates, Greek letters, command symbols, and fraction marker encoding. |
| `math_renderer_html.h` / `.cpp` | HTML utilities for the renderer, split out of `math_renderer.cpp`: escaping (`escape_html`), error markup (`inline_error_html`, `block_error_html`, `join_errors`), font wrappers (`plain_letters`, `upright_html`, `double_struck`), and string trimming. Works on plain strings only — no AST types. |
| `main.cpp` | CLI test harness for reading a `.tex` file and printing the AST. |

### When to open which file

- **Adding a LaTeX command** → `math_lexer.cpp` (tokenize), `math_parser.cpp` (parse into AST), and `math_renderer.cpp` / `math_renderer_symbols.cpp` (render). Commands with limits (`\sum`, `\lim`, …) additionally need a name predicate in `math_renderer_symbols.cpp` so the renderer can emit big-operator markers in display mode.
- **Fixing formula parsing** → `math_parser.cpp`.
- **Fixing HTML formula rendering or generated markers** → `math_renderer.cpp`; string-level HTML utilities (escaping, error markup, font wrappers) live in `math_renderer_html.cpp`.
- **Adding an AST node type** → `expression_types.h`.

---

## `highlight/` — Syntax Highlighting Library

A standalone library with no Qt dependency that tokenizes source code into typed spans using tree-sitter. Built by its own `Makefile` (like `md_lexer_v2`). Integrated grammars: C, C++, Bash, CMake, Make, CSS, GLSL, HTML, JavaScript, JSON, Rust, Zig, XML, and DTD.

`libhighlight.so` is always required by the application, but tree-sitter itself is optional. The Makefile picks the backend at build time:

1. unpacks a `tree-sitter*.zip|tar.gz` archive from the project root (`TS_ARCHIVE_DIR ?= $(PROJECT_ROOT)`) if the sources are missing;
2. uses local `../tree-sitter/tree-sitter*` (headers + `.a` + `queries/highlights.scm`);
3. falls back to system tree-sitter via `pkg-config`;
4. otherwise builds `NoopBackend.cpp` — the same API, `available() == false`, empty token lists.

All tree-sitter sources (core and grammars) live under the `tree-sitter/` folder; the core is at `tree-sitter/tree-sitter`, grammars at `tree-sitter/tree-sitter-<lang>`. The XML grammar is doubled: `tree-sitter-xml/xml` (symbol `tree_sitter_xml`) and `tree-sitter-xml/dtd` (symbol `tree_sitter_dtd`), with queries under `tree-sitter-xml/queries/{xml,dtd}/highlights.scm`. The Zig static library is named `libtree-sitter-md_view.a` (a build artifact to be renamed later).

Exactly one of `TreeSitterBackend.cpp` / `NoopBackend.cpp` is compiled, so there are no duplicate symbols and no `#ifdef` in application code. The integrated grammars are linked statically into `libhighlight.so`; `queries/highlights.scm` are embedded via `xxd` (`obj/queries_data.h`). The C++ and GLSL queries carry `; inherits: c` (tree-sitter does not expand `; inherits:`), so the C query is prepended to them at runtime.

Query predicates are evaluated in `TreeSitterBackend.cpp`: `#match?`, `#lua-match?`, `#eq?`, and `#any-of?`, including their `not-...` negated forms and multiple predicates per capture. `#is?`/`#is-not?` (locals) are not supported — locals are not tracked, so those predicates do not restrict highlighting.

| File | Purpose |
|------|---------|
| `highlight.h` | Public API: `Language`, `Token`, `Highlighter`. `language_from_extension()`, `language_from_file_name()` and `language_from_name()` map file extensions, file names (including `Makefile` and `CMakeLists.txt`) and fence info strings to `Language`. |
| `highlight.cpp` | Dispatcher: picks the tree-sitter backend or the no-op fallback; owns the extension/name mapping tables. HTML is routed to the composite embedded-language highlighter. |
| `backend.h` | Internal seam declaring `make_tree_sitter_highlighter()`, `make_embedded_html_highlighter()` and `tree_sitter_backend_available()`. |
| `EmbeddedHtmlHighlighter.h` / `EmbeddedHtmlHighlighter.cpp` | Composite highlighter for HTML documents. Uses the HTML grammar for markup and delegates the contents of `<style>` and `<script>` blocks to CSS and JavaScript highlighters, translating nested UTF-8 byte offsets back to document offsets and giving nested tokens priority over broad HTML text captures. |
| `TreeSitterBackend.cpp` | Real implementation for one tree-sitter grammar: declares one `tree_sitter_<lang>()` per grammar, concatenates queries as needed, parses with tree-sitter, runs the highlight queries, evaluates predicates, and resolves overlapping captures. |
| `NoopBackend.cpp` | Fallback implementation used when tree-sitter is unavailable. |
| `ColorScheme.h` / `ColorScheme.cpp` | Maps token types to `TokenStyle` (packed `0xRRGGBB`, bold/italic/underline). Shared by all languages; `style_for()` falls back from a composite type to its parent (`string.special.key → string.special → string`). `default_light()` is the current scheme; loading/editing it from the GUI is a separate task. |
| `main.cpp` | CLI test harness: prints tokens for a source file. |

The fixture `highlight/highlight_test.md` contains fenced snippets in every integrated language and is opened in the application (or run through the CLI harness) to eyeball highlighting.

### When to open which file

- **Changing how tokens are classified** → `TreeSitterBackend.cpp` (capture resolution) or the `queries/*.scm` files.
- **Adding a supported language** → `highlight.h` (`Language`), `highlight.cpp` (`language_from_*`), `TreeSitterBackend.cpp` (`extern "C"` grammar symbol, query text, `switch` case), and the `Makefile` (`TS_<LANG>_DIR`, `TS_LOCAL_LIBS_OK`, `TS_LOCAL_QUERIES_OK`, `TS_QUERY`, `TS_LINK`, `obj/queries_data.h`). CMakeLists.txt and Makefile-family files must be detected by `language_from_file_name()`, since their suffixes do not indicate the grammar.
- **Changing colors** → `ColorScheme.cpp` (single shared scheme for all languages).
- **Changing build/auto-unpack behavior** → `Makefile`.

### Notes for changes

- The application never links tree-sitter directly; it only includes `highlight/*.h` and links `libhighlight.so`. Keep `highlight.h` free of tree-sitter types.
- Byte offsets from tree-sitter are UTF-8; Qt positions are UTF-16. `CodeHighlighter` converts between them, including surrogate pairs, and explicitly applies the emoji font to emoji code points — do not use raw offsets on `QTextCursor`/`QSyntaxHighlighter`.
- `EmbeddedHtmlHighlighter` works entirely inside `libhighlight` and must not be moved into the Qt adapter: both preview HTML generation and the CLI highlighter use the same composite behavior.
- `highlight/` has no `Makefile` subdirectory recursion and is not listed in `PROJECT_SOURCES`; its `.cpp` files are collected by the local wildcard-based Makefile. Only headers used by the application need to be visible through `HIGHLIGHT_DIR`.

---

## Repository Layout

```text
qt-cpp-loop-harness/
├── CMakeLists.txt        # build definition; PROJECT_SOURCES uses app/, markdown/, math/ paths
├── .clang-format
├── md_lexer_v2/          # Markdown parser library (own Makefile)
├── Tex_AST_v2/           # LaTeX math parser/renderer library (own Makefile)
├── highlight/             # syntax highlighting library (own Makefile)
├── tree-sitter/           # tree-sitter core and grammar sources
├── app/                  # window shell: main, tabs, settings, search
├── markdown/              # preview subsystem: graphics view, HTML renderer, code blocks, SVG object
├── math/                 # math inline objects: facade, marker scanner, caches, matrix layout
├── samples/               # manual visual test fixtures (.md/.svg/.py)
├── tree-sitter.zip        # optional archive auto-unpacked by highlight/Makefile when sources are missing (TS_ARCHIVE_DIR defaults to the project root)
├── history/, plan/        # investigation notes and task plans
└── build/                # CMake build directories (generated)
```

---

## Integration Points

```text
app/editorwidget.cpp
  └─ calls MarkdownParser::parse()                [md_lexer_v2]
  └─ passes AST to MarkdownGraphicsView::setDocument()

markdown/MarkdownGraphicsView.cpp
  ├─ calls MarkdownUtils::blocks_to_html()        [MarkdownHtmlRenderer]
  ├─ registers and installs math inline objects   [math/]
  ├─ creates code-block controls                   [MarkdownCodeBlocks]
  └─ manages QGraphicsTextItem, scene, and layout

markdown/MarkdownHtmlRenderer.cpp
  ├─ converts MarkdownNode trees to HTML
  ├─ calls math_ast::render_inline_formula()       [Tex_AST_v2]
  ├─ calls math_ast::render_block_formula()        [Tex_AST_v2]
  └─ calls highlight_code_html()                   [highlight]

math/MarkdownMathObjects.cpp
  └─ turns math marker sequences in QTextDocument into Qt inline objects

math/MathSupport.cpp
  └─ shared caches, font/metrics helpers, mini-document factory (minidoc::*), global RenderParams

math/MatrixLayout.cpp
  └─ builds and caches matrix/system layouts; draws glyph delimiters

app/MathRenderDialog.cpp
  └─ live-tunes math::renderParams(); rebuildPreview() is the single preview-rebuild point

markdown/MarkdownCodeBlocks.cpp
  └─ creates copy buttons and scrollable code-block overlays

markdown/CodeHighlighter.cpp
  └─ tokenizes with highlight::Highlighter         [highlight]
  └─ used by CodeEditor (source) and CodeBlockEditor (preview)

markdown/MarkdownSourceNavigation.cpp
  └─ maps source lines to preview positions and preview scroll to source lines

