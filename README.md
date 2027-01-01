<p align="center"><img src="src/app/app.svg" width="68" alt="Tiny Markdown Reader"></p>

# Tiny Markdown Reader

**Windows 10 / 11 x64 · v1.2.1 · 147.5 KiB · 中文 / English**

[中文](#中文) · [English](#english) · [下载 EXE / Download EXE](https://github.com/mings365/TinyMarkdownReader/raw/refs/heads/main/TinyMarkdownReader.exe)

## 中文

Tiny Markdown Reader 是一款 Windows 原生 Markdown 阅读与编辑器。下载单个 EXE 即可使用，无需安装额外运行库。可以在双栏模式下边写边预览，也可以切到阅读模式，通过大纲浏览长文档。

### 快速开始

1. [下载 TinyMarkdownReader.exe](https://github.com/mings365/TinyMarkdownReader/raw/refs/heads/main/TinyMarkdownReader.exe)，双击运行。
2. 将一个或多个 Markdown 文件拖入窗口，或按 `Ctrl+O` 打开文件。
3. 按 `Ctrl+2` 进入双栏模式，编辑左侧源码，在右侧查看排版。按 `Ctrl+Shift+P` 导出 PDF。

界面默认跟随系统语言。在“工具 → 语言 / Language”中切换中文或英文。需要将语言设置随程序携带时，在 EXE 同目录新建空白的 `setting.ini`。

### 功能与边界

- **阅读与编辑**　多标签、文档大纲、查找、独立撤销记录、基础可视化编辑及源码编辑。
- **Markdown**　支持标题、引用、列表、围栏代码、粗斜体、行内代码、管道表格、链接和本地图片。数学公式按普通文本显示。
- **链接与图片**　显式 HTTP/HTTPS 链接由默认浏览器打开，支持文内标题跳转。裸网址不自动转成链接。图片仅从本地加载。危险协议和常见可执行文件后缀按纯文本处理。阅读区可单击 `[书籍](./books/title.pdf)` 这样的本地链接，用默认应用打开 PDF、EPUB、MP3、TXT、MD、Markdown 和支持的图片文件。相对路径以 Markdown 文件所在目录为准。PDF 导出仅保留本地链接的标签文字。
- **打印与 PDF**　导出包含未保存的修改、本地图片、网页链接和文内跳转。默认沿用原文文件名，例如 `报告.v2.md` 导出为 `报告.v2.pdf`。需要启用 Windows 的 Microsoft Print to PDF 功能。直接打印不写入链接注释。
- **文件保存**　支持 UTF-8 及带 BOM 的 UTF-16/32。保存时保留原编码和主要换行格式，替换文件前检查外部修改。

## English

Tiny Markdown Reader is a native Windows app for reading and editing Markdown. Run a single executable with no additional runtime to install. Write alongside a live preview or switch to reading mode and navigate long documents by heading.

### Quick start

1. [Download TinyMarkdownReader.exe](https://github.com/mings365/TinyMarkdownReader/raw/refs/heads/main/TinyMarkdownReader.exe) and double-click it.
2. Drag one or more Markdown files into the window or press `Ctrl+O`.
3. Press `Ctrl+2` to edit on the left and preview on the right. Press `Ctrl+Shift+P` to export a PDF.

The interface follows your Windows display language by default. Choose **Tools → Language** to switch between English and Chinese. To keep the language setting with the app, create an empty `setting.ini` next to the executable.

### Features and limits

- **Reading and editing** — Tabs, document outline, find, independent undo history, basic visual editing and source editing.
- **Markdown** — Headings, blockquotes, lists, fenced code, emphasis, inline code, pipe tables, links and local images. Math expressions appear as plain text.
- **Links and images** — Explicit HTTP and HTTPS links open in your default browser. Heading links jump within the document. Bare URLs, blocked schemes and common executable extensions stay as text. Images load from local files only. Click a local PDF, EPUB, MP3, TXT, MD, Markdown or supported image link in reading mode to open it in the default app. Relative paths resolve from the document folder. PDF export keeps only the label of each local link.
- **Printing and PDF** — Export includes unsaved changes, local images, web links and internal jumps. The suggested filename preserves the original stem, so `report.v2.md` becomes `report.v2.pdf`. Export requires Microsoft Print to PDF. Direct printing omits link annotations.
- **Saving** — Supports UTF-8 and BOM-marked UTF-16/32. Saving preserves the encoding and dominant line endings and checks for external changes before replacement.

## 快捷键 / Keyboard shortcuts

| 操作 | Action | Keys |
|---|---|---|
| 新建、打开、保存 | New, open, save | `Ctrl+N` · `Ctrl+O` · `Ctrl+S` |
| 阅读、双栏、编辑 | Read, split, edit | `Ctrl+1` · `Ctrl+2` · `Ctrl+3` |
| 可视化、源码 | Visual, source | `Ctrl+4` · `Ctrl+5` |
| 粗体、斜体、链接 | Bold, italic, link | `Ctrl+B` · `Ctrl+I` · `Ctrl+K` |
| 大纲、查找 | Outline, find | `Ctrl+Shift+O` · `Ctrl+F` |
| 打印、导出 PDF | Print, export PDF | `Ctrl+P` · `Ctrl+Shift+P` |

## 命令行 / Command line

```powershell
.\TinyMarkdownReader.exe "notes.md" "report.md"
.\TinyMarkdownReader.exe --export-pdf "report.md" "report.pdf"
```

## 从源码构建 / Build from source

在 Windows x64 上使用 Zig 0.15.2 编译 C++17 源码。将 `zig.exe` 加入 `PATH` 或设置 `ZIG_EXE` 指向它，在仓库根目录运行以下命令。构建会检查 PE 导入并更新根目录的 EXE。

On Windows x64, use Zig 0.15.2 to compile the C++17 source. Put `zig.exe` on `PATH` or set `ZIG_EXE` to its full path. Run this command from the repository root to check PE imports and rebuild the executable in place.

```powershell
.\build.bat
```

## 文件校验 / File verification

**v1.2.1** · [TinyMarkdownReader.exe](TinyMarkdownReader.exe) · 151,040 bytes

```powershell
Get-FileHash .\TinyMarkdownReader.exe -Algorithm SHA256
```

```text
C4F071F6F3861418E59CA25D7F27911DD580AC64A6F268A98133ED97230C3ACE
```
