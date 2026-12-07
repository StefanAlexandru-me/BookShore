#pragma once

// =============================================================================
// ai_service.hpp — Future AI & Export Integration Hooks (Header-Only Stub)
// =============================================================================
// This file defines the clean boundary where a future local LLM (e.g. llama.cpp)
// or cloud API client (e.g. Gemini API) can read plain-text Books from ./Vault
// without modifying the core storage engine or UI layout.
// =============================================================================

#include "vault.hpp"

#include <filesystem>
#include <string>

namespace bookshore::ai {

/**
 * Generates a concise summary of all Chapters inside the given Book.
 *
 * Future implementation plan:
 *  1. Iterate over `book.chapters` and load messages with `LoadMessages(...)`.
 *  2. Concatenate chronological entries into a prompt context window.
 *  3. Send the prompt to a local or cloud LLM endpoint and return the summary.
 */
inline std::string SummarizeBook(const Book& book) {
    return "[AI Stub] SummarizeBook('" + book.name +
           "') is not connected to an LLM yet (" +
           std::to_string(book.chapters.size()) + " chapter(s) ready to index).";
}

/**
 * Answers a natural-language question grounded in the notes of a single Book.
 *
 * Future implementation plan:
 *  1. Load messages from all Chapters in `book` (and optionally follow
 *     [[Book/Chapter|Alias]] links one hop deep).
 *  2. Retrieve relevant snippets (keyword or embedding search).
 *  3. Ask the LLM to answer `question` citing matching timestamps and chapters.
 */
inline std::string AskBookQuestion(const Book& book, const std::string& question) {
    return "[AI Stub] AskBookQuestion('" + book.name + "', \"" + question +
           "\") is a placeholder for future RAG / LLM Q&A.";
}

/**
 * Exports structured data extracted from a Book (e.g. timestamps, chapters,
 * links, or LLM-extracted fields) into a CSV file at `outputCsvPath`.
 *
 * Returns true on success, false if not yet implemented or on I/O failure.
 */
inline bool ExportBookToCsv(const Book& book, const std::filesystem::path& outputCsvPath) {
    (void)book;
    (void)outputCsvPath;
    // Future implementation: write header "Book,Chapter,Timestamp,Message"
    // or LLM-structured columns to `outputCsvPath`.
    return false;
}

} // namespace bookshore::ai
