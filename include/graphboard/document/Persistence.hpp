#pragma once

#include <string>

#include "graphboard/core/Types.hpp"
#include "graphboard/document/Document.hpp"

namespace graphboard {

enum class ExportFormat {
    Json,
    Svg,
    Dot,
    Markdown
};

enum class ImportFormat {
    Json,
    CsvEdges
};

class Persistence {
public:
    // Native Document Open / Save / Close
    static Result<Document> open(const std::string& path);
    static Result<void> save(Document& doc, const std::string& path = "");
    static Result<void> close(Document& doc, bool forceDiscard = false);

    // Serialization helpers
    static std::string serializeJson(const Document& doc);
    static Result<Document> deserializeJson(const std::string& jsonText);

    // Import (merges imported nodes/edges into target document)
    static Result<std::size_t> importFromFile(Document& doc, const std::string& path,
                                              ImportFormat format);

    // Export
    static Result<void> exportToFile(const Document& doc, const std::string& path,
                                     ExportFormat format);
    static std::string exportSvg(const Document& doc);
    static std::string exportDot(const Document& doc);
    static std::string exportMarkdown(const Document& doc);
};

} // namespace graphboard
