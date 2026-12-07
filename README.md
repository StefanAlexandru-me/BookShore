# BookShore

An offline-first, chat-style personal journaling desktop prototype written in beginner-readable **C++17** using **SDL3** and **Dear ImGui** (`imgui_impl_sdl3` + `imgui_impl_sdlrenderer3`), backed directly by a local **Obsidian-compatible Markdown vault** (`./Vault/`).

> Built as a clean, self-contained functional prototype for a university presentation, structured so it compiles on desktop today and can be packaged with the Android NDK later.

---

## Features

- **100% Offline Plain-Text Vault (`./Vault/`)**:
  - **Books** are folders (`./Vault/Journal/`, `./Vault/Recipes/`), each with an optional `book.cfg` storing an RGB accent color.
  - **Chapters** are standard `.md` files (`./Vault/Journal/2026-12-07.md`).
  - **Chat Bubbles** are appended using collision-proof HTML comments (`<!-- msg:YYYY-MM-DD HH:MM -->`) so Obsidian renders every chapter cleanly while BookShore reloads each message as an individual bubble.
  - Any accidental `<!-- msg:` inside message text is automatically escaped to `&lt;!-- msg:` on save and unescaped on load.
- **Cross-Book Hyperlinks (`[Book: Chapter]`)**:
  - Typing `[` in the bottom composer opens a live filtered autocomplete list of every `Book: Chapter` across the entire vault.
  - On send, every `[BookName: ChapterName]` tag is converted to standard Obsidian wikilink format `[[BookName/ChapterName|ChapterName]]`, and missing Book folders or Chapter `.md` files are automatically created.
  - Hyperlinks render as colored clickable buttons inside chat bubbles; clicking one immediately navigates to that Book and Chapter.
- **Automatic Sample Vault**:
  - On first launch, if `./Vault` does not exist, BookShore creates `Journal` and `Recipes` with starter chapters and cross-linked sample messages.
- **Gemini-Inspired Single-Window Layout**:
  - Colored top bar with `[Menu]` toggle, active Chapter title, and reserved `RenderTopBarRightSlot()` hook.
  - Collapsible accordion side drawer with Book/Chapter creation and `[Open in Obsidian]`.
  - Scrollable timestamped message feed and bottom composer bar with `[Photo]` and `[Mic]` placeholders.

---

## Build & Run

`CMakeLists.txt` automatically downloads and builds **SDL3** and **Dear ImGui** via `FetchContent` — no manual library installation is required.

### Prerequisites
- CMake 3.20+
- A C++17 compiler (GCC, Clang, or MSVC)
- Git (used by CMake `FetchContent` during the first configure)
- *Linux only:* standard display development libraries required when compiling SDL3 from source (e.g., on Debian/Ubuntu: `sudo apt install libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libwayland-dev libxkbcommon-dev libdrm-dev libgbm-dev`).

### Build Commands

```bash
cmake -B build
cmake --build build
```

*(Optional faster parallel build: `cmake --build build -j`)*

### Run

- **Linux / macOS:**
  ```bash
  ./build/BookShore
  ```
- **Windows (Visual Studio / MSVC):**
  ```powershell
  .\build\Debug\BookShore.exe
  ```
- **Windows (MinGW / Ninja):**
  ```powershell
  .\build\BookShore.exe
  ```

---

## Optional: Install & Open in Obsidian

BookShore reads and writes Markdown files directly and works **100% offline without Obsidian**. If you also want to view your `./Vault` graph and notes inside Obsidian:

- **Linux / macOS:**
  ```bash
  chmod +x scripts/setup_obsidian.sh
  ./scripts/setup_obsidian.sh
  ```
- **Windows (PowerShell):**
  ```powershell
  powershell -ExecutionPolicy Bypass -File scripts/setup_obsidian.ps1
  ```

Once Obsidian is installed, click **`[Open in Obsidian]`** at the bottom of the side drawer to open `./Vault` directly in Obsidian.

---

## Project File Structure

```text
BookShore/
├── CMakeLists.txt             # Self-contained FetchContent build (SDL3 + Dear ImGui)
├── README.md
├── scripts/
│   ├── setup_obsidian.sh      # Optional Obsidian downloader (Linux/macOS)
│   └── setup_obsidian.ps1     # Optional Obsidian downloader (Windows)
└── src/
    ├── main.cpp               # SDL3 window/renderer setup and Dear ImGui main loop
    ├── vault.hpp / vault.cpp  # Book/Chapter/Message structs, vault scanning, escaped I/O
    ├── parser.hpp / parser.cpp# [Book: Chapter] parsing, auto-creation, wikilink tokenizer
    ├── ui.hpp / ui.cpp        # Top bar, accordion drawer, bubble feed, composer + autocomplete
    └── ai_service.hpp         # Header-only stubs for future LLM summarization & Q&A hooks
```
