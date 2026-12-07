#pragma once

#include "parser.hpp"
#include "vault.hpp"

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace bookshore {

// Holds all runtime UI state for the BookShore application.
struct AppState {
    std::filesystem::path vaultRoot = "./Vault";
    std::vector<Book> books;

    std::string activeBookName;
    std::string activeChapterName;
    std::vector<Message> activeMessages;

    // Navigation drawer state
    bool drawerOpen = true;
    std::map<std::string, bool> expandedBooks;

    // Inline Book / Chapter creation buffers inside the drawer
    char newBookName[128] = {};
    std::string creatingChapterForBook;
    char newChapterName[128] = {};

    // Bottom composer input state
    char inputBuffer[4096] = {};
    size_t inputCursorPos = 0;
    bool requestInputFocus = false;
    bool pendingCursorUpdate = false;
    int desiredCursorPos = 0;
    bool scrollToBottom = true;

    // Status message shown in the drawer (e.g., Obsidian launch status or placeholders)
    std::string statusMessage;
};

// Initializes ./Vault if missing, scans all Books/Chapters, and opens the first chapter.
void InitAppState(AppState& state, const std::filesystem::path& vaultRoot = "./Vault");

// Re-scans ./Vault from disk and refreshes the active Chapter's messages.
void ReloadVault(AppState& state);

// Switches the active Book & Chapter, creating them if needed, and loads messages.
void SelectChapter(AppState& state,
                   const std::string& bookName,
                   const std::string& chapterName);

// Dedicated empty hook reserving space on the right side of the top bar
// for extra buttons (e.g., AI summary, search, export) to be added later.
void RenderTopBarRightSlot();

// Renders the complete Gemini-inspired single-window BookShore interface.
void RenderAppUI(AppState& state);

} // namespace bookshore
