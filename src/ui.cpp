#include "ui.hpp"

#include "ai_service.hpp" // Included so future AI hooks are ready to wire into the UI
#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace bookshore {

namespace {

// Find a pointer to the currently active Book (or nullptr if none selected).
const Book* FindBook(const AppState& state, const std::string& bookName) {
    for (const Book& book : state.books) {
        if (book.name == bookName) {
            return &book;
        }
    }
    return nullptr;
}

// Find the full file path for (bookName, chapterName).
std::filesystem::path FindChapterPath(const AppState& state,
                                      const std::string& bookName,
                                      const std::string& chapterName) {
    const Book* book = FindBook(state, bookName);
    if (book != nullptr) {
        for (const Chapter& ch : book->chapters) {
            if (ch.name == chapterName) {
                return ch.filePath;
            }
        }
    }
    return state.vaultRoot / SanitizeFileName(bookName) / (SanitizeFileName(chapterName) + ".md");
}

// Replace the active "[query" slice in state.inputBuffer with "[Book: Chapter] ".
void ApplyAutocompleteSelection(AppState& state,
                                size_t bracketPos,
                                size_t cursorPos,
                                const LinkTarget& chosen) {
    std::string current(state.inputBuffer);
    size_t safeBracket = std::min(bracketPos, current.size());
    size_t safeCursor = std::min(cursorPos, current.size());
    if (safeCursor < safeBracket) {
        safeCursor = safeBracket;
    }

    std::string replacement = "[" + chosen.book + ": " + chosen.chapter + "] ";
    std::string updated = current.substr(0, safeBracket) + replacement + current.substr(safeCursor);

    std::snprintf(state.inputBuffer, sizeof(state.inputBuffer), "%s", updated.c_str());
    size_t newCursor = std::min(safeBracket + replacement.size(), sizeof(state.inputBuffer) - 1);
    state.inputCursorPos = newCursor;
    state.desiredCursorPos = static_cast<int>(newCursor);
    state.pendingCursorUpdate = true;
    state.requestInputFocus = true;
}

// Send the text currently typed in the bottom composer to the active Chapter .md file.
void SendCurrentMessage(AppState& state) {
    std::string rawText = TrimWhitespace(state.inputBuffer);
    if (rawText.empty()) {
        return;
    }
    if (state.activeBookName.empty() || state.activeChapterName.empty()) {
        state.statusMessage = "Select or create a Chapter before sending a message.";
        return;
    }

    // Parse [Book: Chapter] links, auto-create missing targets, and convert to [[Book/Chapter|Chapter]]
    bool createdAnyNewFiles = false;
    std::string convertedText =
        ConvertInputLinksToWikilinks(rawText, state.vaultRoot, createdAnyNewFiles);

    std::filesystem::path chapterPath =
        FindChapterPath(state, state.activeBookName, state.activeChapterName);

    if (AppendMessage(chapterPath, convertedText)) {
        state.inputBuffer[0] = '\0';
        state.inputCursorPos = 0;
        state.scrollToBottom = true;
        state.requestInputFocus = true;

        if (createdAnyNewFiles) {
            state.statusMessage = "Auto-created linked Book/Chapter in ./Vault.";
            ReloadVault(state);
        } else {
            state.activeMessages = LoadMessages(chapterPath);
        }
    } else {
        state.statusMessage = "Error: Could not write message to chapter file.";
    }
}

// Callback used by ImGui::InputText to track the cursor position and support Tab completion.
struct ComposerCallbackData {
    AppState* state = nullptr;
    AutocompleteContext autocomplete;
    std::vector<LinkTarget> suggestions;
};

int ComposerInputCallback(ImGuiInputTextCallbackData* data) {
    auto* ctx = static_cast<ComposerCallbackData*>(data->UserData);
    if (ctx == nullptr || ctx->state == nullptr) {
        return 0;
    }

    AppState& state = *ctx->state;

    // Apply a deferred cursor move (for example, right after clicking an autocomplete entry)
    if (state.pendingCursorUpdate) {
        int clamped = std::clamp(state.desiredCursorPos, 0, data->BufTextLen);
        data->CursorPos = clamped;
        data->SelectionStart = clamped;
        data->SelectionEnd = clamped;
        state.pendingCursorUpdate = false;
    }

    // Press Tab to accept the top matching [Book: Chapter] suggestion
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
        if (ctx->autocomplete.active && !ctx->suggestions.empty()) {
            const LinkTarget& first = ctx->suggestions[0];
            int start = static_cast<int>(ctx->autocomplete.bracketPos);
            int length = data->CursorPos - start;
            if (start >= 0 && length >= 0 && start + length <= data->BufTextLen) {
                std::string replacement = "[" + first.book + ": " + first.chapter + "] ";
                data->DeleteChars(start, length);
                data->InsertChars(start, replacement.c_str());
            }
        }
    }

    state.inputCursorPos = static_cast<size_t>(std::max(0, data->CursorPos));
    return 0;
}

// Renders message text with natural word wrapping and inline clickable hyperlink buttons.
void RenderMessageSegments(const std::vector<MessageSegment>& segments,
                           float maxWidth,
                           int messageIndex,
                           bool& hasClickedLink,
                           LinkTarget& outClickedLink) {
    float lineWidth = 0.0f;
    float spaceWidth = ImGui::CalcTextSize(" ").x;
    float framePadX = ImGui::GetStyle().FramePadding.x;
    int widgetId = 0;

    auto startNewLine = [&]() {
        lineWidth = 0.0f;
    };

    for (const MessageSegment& seg : segments) {
        if (seg.isLink) {
            std::string label = "[" + seg.text + "]";
            float buttonWidth = ImGui::CalcTextSize(label.c_str()).x + framePadX * 2.0f + 4.0f;

            if (lineWidth > 0.0f && lineWidth + buttonWidth > maxWidth) {
                startNewLine();
            } else if (lineWidth > 0.0f) {
                ImGui::SameLine(0.0f, 4.0f);
                lineWidth += 4.0f;
            }

            ImGui::PushID(messageIndex * 1000 + widgetId++);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.36f, 0.58f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.48f, 0.76f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.14f, 0.30f, 0.50f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.96f, 1.0f, 1.0f));

            if (ImGui::SmallButton(label.c_str())) {
                hasClickedLink = true;
                outClickedLink = LinkTarget{seg.targetBook, seg.targetChapter};
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Open %s / %s", seg.targetBook.c_str(), seg.targetChapter.c_str());
            }

            ImGui::PopStyleColor(4);
            ImGui::PopID();

            lineWidth += buttonWidth;
        } else {
            // Split plain text by newlines, then word-by-word for clean wrapping
            size_t pos = 0;
            while (pos < seg.text.size()) {
                if (seg.text[pos] == '\n') {
                    // Force a line break
                    if (lineWidth == 0.0f) {
                        ImGui::TextUnformatted("");
                    }
                    startNewLine();
                    ++pos;
                    continue;
                }

                // Collect spaces or one word up to next space/newline
                size_t nextBreak = pos;
                while (nextBreak < seg.text.size() &&
                       seg.text[nextBreak] != ' ' &&
                       seg.text[nextBreak] != '\n') {
                    ++nextBreak;
                }

                bool hadLeadingSpace = false;
                if (nextBreak == pos && seg.text[pos] == ' ') {
                    // Consume runs of spaces as a single space separator
                    while (pos < seg.text.size() && seg.text[pos] == ' ') {
                        ++pos;
                    }
                    if (lineWidth > 0.0f && pos < seg.text.size() && seg.text[pos] != '\n') {
                        ImGui::SameLine(0.0f, spaceWidth);
                        lineWidth += spaceWidth;
                    }
                    continue;
                }

                std::string word = seg.text.substr(pos, nextBreak - pos);
                pos = nextBreak;

                bool trailingSpace = false;
                if (pos < seg.text.size() && seg.text[pos] == ' ') {
                    trailingSpace = true;
                    ++pos;
                }

                float wordWidth = ImGui::CalcTextSize(word.c_str()).x;
                if (lineWidth > 0.0f && lineWidth + wordWidth > maxWidth) {
                    startNewLine();
                } else if (lineWidth > 0.0f) {
                    ImGui::SameLine(0.0f, 0.0f);
                }
                (void)hadLeadingSpace;

                ImGui::TextUnformatted(word.c_str());
                lineWidth += wordWidth;

                if (trailingSpace && lineWidth + spaceWidth <= maxWidth) {
                    ImGui::SameLine(0.0f, 0.0f);
                    ImGui::Dummy(ImVec2(spaceWidth, 0.0f));
                    lineWidth += spaceWidth;
                }
            }
        }
    }
}

void RenderTopBar(AppState& state, float totalWidth) {
    const float kTopBarHeight = 52.0f;

    // Subtly tint the top bar background using the active Book's RGB accent color
    ImVec4 topBarBg(0.14f, 0.16f, 0.20f, 1.0f);
    ImVec4 accentBtn(0.24f, 0.34f, 0.48f, 1.0f);
    const Book* activeBook = FindBook(state, state.activeBookName);
    if (activeBook != nullptr) {
        topBarBg = ImVec4(
            0.10f + activeBook->colorR * 0.28f,
            0.10f + activeBook->colorG * 0.28f,
            0.12f + activeBook->colorB * 0.28f,
            1.0f);
        accentBtn = ImVec4(
            0.16f + activeBook->colorR * 0.42f,
            0.16f + activeBook->colorG * 0.42f,
            0.18f + activeBook->colorB * 0.42f,
            1.0f);
    }

    ImGui::PushStyleColor(ImGuiCol_ChildBg, topBarBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
    ImGui::BeginChild("TopBar", ImVec2(totalWidth, kTopBarHeight), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    // 1. Left: Solid-colored [Menu] button toggling the side drawer
    ImGui::PushStyleColor(ImGuiCol_Button, accentBtn);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                          ImVec4(std::min(1.0f, accentBtn.x + 0.10f),
                                 std::min(1.0f, accentBtn.y + 0.10f),
                                 std::min(1.0f, accentBtn.z + 0.10f),
                                 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                          ImVec4(accentBtn.x * 0.85f, accentBtn.y * 0.85f, accentBtn.z * 0.85f, 1.0f));

    if (ImGui::Button("[Menu]", ImVec2(76.0f, 32.0f))) {
        state.drawerOpen = !state.drawerOpen;
    }
    ImGui::PopStyleColor(3);

    // 2. Center: Active Chapter title (with parent Book context)
    std::string headerTitle = state.activeChapterName.empty()
                                  ? "BookShore"
                                  : (state.activeBookName + "  /  " + state.activeChapterName);
    float textWidth = ImGui::CalcTextSize(headerTitle.c_str()).x;
    float centerX = std::max(100.0f, (totalWidth - textWidth) * 0.5f);

    ImGui::SameLine();
    ImGui::SetCursorPosX(centerX);
    ImGui::SetCursorPosY(17.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.97f, 0.99f, 1.0f));
    ImGui::TextUnformatted(headerTitle.c_str());
    ImGui::PopStyleColor();

    // 3. Right: Dedicated reserved slot for future header actions
    const float kRightSlotWidth = 110.0f;
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(centerX + textWidth + 16.0f, totalWidth - kRightSlotWidth - 12.0f));
    ImGui::SetCursorPosY(10.0f);
    ImGui::BeginGroup();
    RenderTopBarRightSlot();
    ImGui::EndGroup();

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void RenderSideDrawer(AppState& state, float drawerWidth, float bodyHeight) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.12f, 0.14f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 10.0f));
    ImGui::BeginChild("SideDrawer", ImVec2(drawerWidth, bodyHeight), true);

    ImGui::TextColored(ImVec4(0.75f, 0.78f, 0.84f, 1.0f), "VAULT BOOKS");
    ImGui::Separator();
    ImGui::Spacing();

    // Reserve footer space at the bottom for New Book + [Open in Obsidian] + status text
    float footerHeight = state.statusMessage.empty() ? 102.0f : 146.0f;
    float listHeight = std::max(100.0f, ImGui::GetContentRegionAvail().y - footerHeight);

    ImGui::BeginChild("BookListScroll", ImVec2(0.0f, listHeight), false);

    // Track deferred actions so we don't mutate state.books while iterating over it
    std::string bookToSelect;
    std::string chapterToSelect;
    bool needsReload = false;

    for (const Book& book : state.books) {
        bool isExpanded = state.expandedBooks[book.name];
        ImVec4 bookColor(book.colorR, book.colorG, book.colorB, 1.0f);

        ImGui::PushID(book.name.c_str());

        // Small colored accent rectangle next to each Book
        ImVec2 cursor = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(
            ImVec2(cursor.x, cursor.y + 4.0f),
            ImVec2(cursor.x + 8.0f, cursor.y + 22.0f),
            ImGui::ColorConvertFloat4ToU32(bookColor),
            2.0f);

        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 14.0f);

        // Accordion toggle button for the Book
        std::string bookLabel = std::string(isExpanded ? "v " : "> ") + book.name;
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.17f, 0.20f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.24f, 0.28f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.26f, 0.28f, 0.33f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));

        if (ImGui::Button(bookLabel.c_str(), ImVec2(-1.0f, 26.0f))) {
            state.expandedBooks[book.name] = !isExpanded;
            isExpanded = !isExpanded;
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);

        // Expanded accordion: list all Chapters + inline [+] New Chapter control
        if (isExpanded) {
            ImGui::Indent(18.0f);

            for (const Chapter& ch : book.chapters) {
                bool isActive = (state.activeBookName == book.name &&
                                 state.activeChapterName == ch.name);

                if (isActive) {
                    ImGui::PushStyleColor(ImGuiCol_Button,
                                          ImVec4(book.colorR * 0.65f,
                                                 book.colorG * 0.65f,
                                                 book.colorB * 0.65f,
                                                 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                                          ImVec4(book.colorR * 0.78f,
                                                 book.colorG * 0.78f,
                                                 book.colorB * 0.78f,
                                                 1.0f));
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.14f, 0.17f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.19f, 0.21f, 0.25f, 1.0f));
                }
                ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));

                std::string chLabel = "  " + ch.name;
                if (ImGui::Button(chLabel.c_str(), ImVec2(-1.0f, 24.0f))) {
                    bookToSelect = book.name;
                    chapterToSelect = ch.name;
                }

                ImGui::PopStyleVar();
                ImGui::PopStyleColor(2);
            }

            // Inline control to add a new Chapter inside this Book
            if (state.creatingChapterForBook == book.name) {
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 42.0f);
                bool enterPressed = ImGui::InputTextWithHint(
                    "##NewChapterInput",
                    "Chapter name...",
                    state.newChapterName,
                    sizeof(state.newChapterName),
                    ImGuiInputTextFlags_EnterReturnsTrue);

                ImGui::SameLine(0.0f, 4.0f);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.50f, 0.36f, 1.0f));
                bool addClicked = ImGui::Button("[+]", ImVec2(36.0f, 0.0f));
                ImGui::PopStyleColor();

                if (enterPressed || addClicked) {
                    std::string safeChapter = SanitizeFileName(state.newChapterName);
                    if (!safeChapter.empty()) {
                        CreateChapter(state.vaultRoot, book.name, safeChapter);
                        bookToSelect = book.name;
                        chapterToSelect = safeChapter;
                        needsReload = true;
                        state.newChapterName[0] = '\0';
                        state.creatingChapterForBook.clear();
                    }
                }
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.15f, 0.18f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.68f, 0.72f, 0.78f, 1.0f));
                if (ImGui::Button("[+] New Chapter", ImVec2(-1.0f, 22.0f))) {
                    state.creatingChapterForBook = book.name;
                    state.newChapterName[0] = '\0';
                }
                ImGui::PopStyleColor(2);
            }

            ImGui::Unindent(18.0f);
            ImGui::Spacing();
        }

        ImGui::PopID();
    }

    ImGui::EndChild(); // BookListScroll

    // Apply any deferred selection or creation safely outside the loop
    if (needsReload) {
        ReloadVault(state);
    }
    if (!bookToSelect.empty() && !chapterToSelect.empty()) {
        SelectChapter(state, bookToSelect, chapterToSelect);
    }

    // Drawer footer: inline New Book creator + [Open in Obsidian] button
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.72f, 0.75f, 0.80f, 1.0f), "New Book");

    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 44.0f);
    bool enterBook = ImGui::InputTextWithHint(
        "##NewBookInput",
        "Book name...",
        state.newBookName,
        sizeof(state.newBookName),
        ImGuiInputTextFlags_EnterReturnsTrue);

    ImGui::SameLine(0.0f, 4.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.24f, 0.46f, 0.72f, 1.0f));
    bool addBookClicked = ImGui::Button("[+]##AddBook", ImVec2(38.0f, 0.0f));
    ImGui::PopStyleColor();

    if (enterBook || addBookClicked) {
        std::string safeBook = SanitizeFileName(state.newBookName);
        if (!safeBook.empty()) {
            CreateBook(state.vaultRoot, safeBook);
            state.expandedBooks[safeBook] = true;
            state.creatingChapterForBook = safeBook;
            state.newBookName[0] = '\0';
            state.newChapterName[0] = '\0';
            state.statusMessage = "Created Book '" + safeBook + "'. Add a Chapter to begin.";
            ReloadVault(state);
        }
    }

    ImGui::Spacing();

    // [Open in Obsidian] button
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.36f, 0.25f, 0.56f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.45f, 0.32f, 0.68f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.30f, 0.20f, 0.48f, 1.0f));
    if (ImGui::Button("[Open in Obsidian]", ImVec2(-1.0f, 30.0f))) {
        OpenVaultInObsidian(state.vaultRoot, state.statusMessage);
    }
    ImGui::PopStyleColor(3);

    if (!state.statusMessage.empty()) {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.86f, 0.80f, 0.56f, 1.0f));
        ImGui::TextWrapped("%s", state.statusMessage.c_str());
        ImGui::PopStyleColor();
    }

    ImGui::EndChild(); // SideDrawer
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void RenderMessageFeed(AppState& state, float feedHeight) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.09f, 0.11f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 14.0f));
    ImGui::BeginChild("MessageFeed", ImVec2(0.0f, feedHeight), false);

    if (state.activeBookName.empty() || state.activeChapterName.empty()) {
        ImGui::TextColored(ImVec4(0.65f, 0.68f, 0.74f, 1.0f),
                           "No active chapter selected. Open the [Menu] drawer to pick or create one.");
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        return;
    }

    if (state.activeMessages.empty()) {
        ImGui::TextColored(ImVec4(0.60f, 0.64f, 0.70f, 1.0f),
                           "This chapter is empty. Type a note below and press Enter to add the first bubble.");
    }

    const Book* activeBook = FindBook(state, state.activeBookName);
    ImVec4 borderCol(0.24f, 0.27f, 0.33f, 1.0f);
    if (activeBook != nullptr) {
        borderCol = ImVec4(
            0.18f + activeBook->colorR * 0.35f,
            0.18f + activeBook->colorG * 0.35f,
            0.20f + activeBook->colorB * 0.35f,
            0.85f);
    }

    bool clickedLink = false;
    LinkTarget clickedTarget;

    float availWidth = ImGui::GetContentRegionAvail().x;
    float maxBubbleContentWidth = std::max(180.0f, std::min(760.0f, availWidth - 36.0f));
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    for (int i = 0; i < static_cast<int>(state.activeMessages.size()); ++i) {
        const Message& msg = state.activeMessages[i];

        // Split draw channels so the bubble rectangle is drawn behind the text/buttons
        drawList->ChannelsSplit(2);
        drawList->ChannelsSetCurrent(1);

        ImVec2 startCursor = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(startCursor.x + 12.0f, startCursor.y + 8.0f));

        ImGui::BeginGroup();

        // Timestamp header
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.58f, 0.63f, 0.70f, 1.0f));
        ImGui::TextUnformatted(msg.timestamp.c_str());
        ImGui::PopStyleColor();

        ImGui::Spacing();

        // Message body with wrapped text + clickable [[Book/Chapter|Alias]] links
        std::vector<MessageSegment> segments = TokenizeMessageForDisplay(msg.text);
        RenderMessageSegments(segments, maxBubbleContentWidth, i, clickedLink, clickedTarget);

        ImGui::EndGroup();

        ImVec2 contentMin = ImGui::GetItemRectMin();
        ImVec2 contentMax = ImGui::GetItemRectMax();

        // Draw solid rounded bubble background on channel 0
        drawList->ChannelsSetCurrent(0);
        ImVec2 bgMin(startCursor.x, startCursor.y);
        ImVec2 bgMax(std::max(contentMax.x + 14.0f, startCursor.x + 170.0f), contentMax.y + 10.0f);
        (void)contentMin;

        drawList->AddRectFilled(bgMin, bgMax, IM_COL32(30, 34, 42, 255), 8.0f);
        drawList->AddRect(bgMin, bgMax, ImGui::ColorConvertFloat4ToU32(borderCol), 8.0f, 0, 1.2f);
        drawList->ChannelsMerge();

        // Advance cursor cleanly below the bubble
        ImGui::SetCursorScreenPos(ImVec2(startCursor.x, bgMax.y + 10.0f));
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
    }

    if (state.scrollToBottom) {
        ImGui::SetScrollHereY(1.0f);
        state.scrollToBottom = false;
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    // Navigate immediately when the user clicked any cross-book link
    if (clickedLink) {
        SelectChapter(state, clickedTarget.book, clickedTarget.chapter);
    }
}

void RenderComposerBar(AppState& state) {
    const float kComposerHeight = 58.0f;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.12f, 0.15f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 12.0f));
    ImGui::BeginChild("ComposerBar", ImVec2(0.0f, kComposerHeight), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    // 1. Left: Plain solid-colored [Photo] placeholder button
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.24f, 0.28f, 0.34f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.30f, 0.34f, 0.42f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.24f, 0.30f, 1.0f));
    if (ImGui::Button("[Photo]", ImVec2(72.0f, 32.0f))) {
        state.statusMessage = "[Photo] attachment support is a placeholder for a future milestone.";
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Photo attachments (placeholder)");
    }
    ImGui::PopStyleColor(3);

    ImGui::SameLine(0.0f, 8.0f);

    // Compute live [Book: Chapter] autocomplete context before rendering InputText
    AutocompleteContext ac = FindActiveLinkQuery(state.inputBuffer, state.inputCursorPos);
    std::vector<LinkTarget> suggestions;
    if (ac.active) {
        suggestions = FilterVaultLinks(state.books, ac.query);
    }

    // 2. Center: Message input box + [Send] button
    float rightControlsWidth = 68.0f + 8.0f + 60.0f + 8.0f; // [Send] + spacing + [Mic]
    float inputWidth = std::max(120.0f, ImGui::GetContentRegionAvail().x - rightControlsWidth);

    if (state.requestInputFocus) {
        ImGui::SetKeyboardFocusHere();
        state.requestInputFocus = false;
    }

    ComposerCallbackData cbData;
    cbData.state = &state;
    cbData.autocomplete = ac;
    cbData.suggestions = suggestions;

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 7.0f));
    ImGui::SetNextItemWidth(inputWidth);
    bool enterPressed = ImGui::InputTextWithHint(
        "##MessageInput",
        "Write a note... type '[' to link [Book: Chapter]",
        state.inputBuffer,
        sizeof(state.inputBuffer),
        ImGuiInputTextFlags_EnterReturnsTrue |
            ImGuiInputTextFlags_CallbackAlways |
            ImGuiInputTextFlags_CallbackCompletion,
        ComposerInputCallback,
        &cbData);
    ImGui::PopStyleVar();

    ImVec2 inputMin = ImGui::GetItemRectMin();

    ImGui::SameLine(0.0f, 8.0f);

    // [Send] button
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.48f, 0.76f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.28f, 0.56f, 0.85f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.16f, 0.40f, 0.66f, 1.0f));
    bool sendClicked = ImGui::Button("[Send]", ImVec2(68.0f, 32.0f));
    ImGui::PopStyleColor(3);

    ImGui::SameLine(0.0f, 8.0f);

    // 3. Right: Plain solid-colored [Mic] placeholder button
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.24f, 0.28f, 0.34f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.30f, 0.34f, 0.42f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.24f, 0.30f, 1.0f));
    if (ImGui::Button("[Mic]", ImVec2(60.0f, 32.0f))) {
        state.statusMessage = "[Mic] voice note recording is a placeholder for a future milestone.";
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Voice notes (placeholder)");
    }
    ImGui::PopStyleColor(3);

    if (enterPressed || sendClicked) {
        SendCurrentMessage(state);
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    // Live floating autocomplete popup attached directly above the text input
    if (ac.active) {
        ImGui::SetNextWindowPos(ImVec2(inputMin.x, inputMin.y - 6.0f),
                                ImGuiCond_Always,
                                ImVec2(0.0f, 1.0f));
        ImGui::SetNextWindowSizeConstraints(ImVec2(std::max(260.0f, std::min(420.0f, inputWidth)), 0.0f),
                                            ImVec2(std::max(260.0f, inputWidth), 220.0f));

        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.14f, 0.16f, 0.20f, 0.98f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.32f, 0.48f, 0.72f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 8.0f));

        ImGuiWindowFlags popupFlags =
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoFocusOnAppearing |
            ImGuiWindowFlags_AlwaysAutoResize;

        if (ImGui::Begin("##LinkAutocompletePopup", nullptr, popupFlags)) {
            ImGui::TextColored(ImVec4(0.65f, 0.76f, 0.92f, 1.0f),
                               "Cross-Book Link (click or press Tab):");
            ImGui::Separator();

            if (suggestions.empty()) {
                ImGui::TextColored(ImVec4(0.70f, 0.72f, 0.76f, 1.0f),
                                   "No existing match. Type [Book: Chapter] to auto-create on send.");
            } else {
                const size_t maxShown = std::min<size_t>(suggestions.size(), 8);
                for (size_t i = 0; i < maxShown; ++i) {
                    const LinkTarget& target = suggestions[i];
                    std::string itemLabel = target.book + ": " + target.chapter;
                    if (ImGui::Selectable(itemLabel.c_str())) {
                        ApplyAutocompleteSelection(state, ac.bracketPos, state.inputCursorPos, target);
                    }
                }
            }
        }
        ImGui::End();

        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
    }
}

} // namespace

void InitAppState(AppState& state, const std::filesystem::path& vaultRoot) {
    state.vaultRoot = vaultRoot;
    InitializeSampleVaultIfMissing(state.vaultRoot);
    state.books = ScanVault(state.vaultRoot);

    // Open the first Book & Chapter automatically so the app is ready on launch
    for (const Book& book : state.books) {
        if (!book.chapters.empty()) {
            state.expandedBooks[book.name] = true;
            SelectChapter(state, book.name, book.chapters[0].name);
            break;
        }
    }
}

void ReloadVault(AppState& state) {
    state.books = ScanVault(state.vaultRoot);
    if (!state.activeBookName.empty() && !state.activeChapterName.empty()) {
        std::filesystem::path chapterPath =
            FindChapterPath(state, state.activeBookName, state.activeChapterName);
        state.activeMessages = LoadMessages(chapterPath);
    }
}

void SelectChapter(AppState& state,
                   const std::string& bookName,
                   const std::string& chapterName) {
    std::string safeBook = SanitizeFileName(bookName);
    std::string safeChapter = SanitizeFileName(chapterName);
    if (safeBook.empty() || safeChapter.empty()) {
        return;
    }

    bool createdAny = false;
    EnsureBookAndChapterExist(state.vaultRoot, safeBook, safeChapter, createdAny);
    if (createdAny) {
        state.books = ScanVault(state.vaultRoot);
    }

    state.activeBookName = safeBook;
    state.activeChapterName = safeChapter;
    state.expandedBooks[safeBook] = true;

    std::filesystem::path chapterPath = FindChapterPath(state, safeBook, safeChapter);
    state.activeMessages = LoadMessages(chapterPath);
    state.scrollToBottom = true;
}

void RenderTopBarRightSlot() {
    // Intentionally empty placeholder slot on the right side of the top header.
    // Future buttons (e.g., AI Summarize via bookshore::ai::SummarizeBook, Search,
    // or Settings) can be rendered right here without changing the header layout.
}

void RenderAppUI(AppState& state) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);

    ImGuiWindowFlags rootFlags =
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.08f, 0.09f, 0.11f, 1.0f));

    ImGui::Begin("BookShoreRoot", nullptr, rootFlags);

    float totalWidth = viewport->WorkSize.x;
    float totalHeight = viewport->WorkSize.y;

    // 1. Top Bar (full width)
    RenderTopBar(state, totalWidth);

    // Remaining area below the top bar
    float bodyHeight = std::max(100.0f, totalHeight - 52.0f);

    // 2. Collapsible Side Drawer (Left Panel)
    float drawerWidth = 0.0f;
    if (state.drawerOpen) {
        drawerWidth = std::min(270.0f, totalWidth * 0.42f);
        RenderSideDrawer(state, drawerWidth, bodyHeight);
        ImGui::SameLine(0.0f, 0.0f);
    }

    // 3 & 4. Center Message Feed + Bottom Composer Bar (Right/Main Column)
    float mainWidth = std::max(200.0f, totalWidth - drawerWidth);
    ImGui::BeginChild("MainColumn", ImVec2(mainWidth, bodyHeight), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    float feedHeight = std::max(60.0f, bodyHeight - 58.0f);
    RenderMessageFeed(state, feedHeight);
    RenderComposerBar(state);

    ImGui::EndChild(); // MainColumn

    ImGui::End(); // BookShoreRoot

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

} // namespace bookshore
