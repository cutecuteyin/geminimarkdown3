#pragma once

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>

#include "graphboard/core/Raii.hpp"
#include "graphboard/document/Command.hpp"
#include "graphboard/document/Document.hpp"
#include "graphboard/document/Persistence.hpp"
#include "graphboard/graph/ForceLayout.hpp"
#include "graphboard/graph/KnowledgeGraph.hpp"
#include "graphboard/tools/ToolModules.hpp"
#include "graphboard/whiteboard/Whiteboard.hpp"

namespace graphboard {

// Top-level application owning all subsystems under strict RAII semantics.
// Supports signal-driven Graceful Shutdown with dirty-document recovery snapshot.
class Application {
public:
    explicit Application(std::string recoveryPath = ".graphboard_recovery.json");
    ~Application() noexcept;

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    // Lifecycle
    void startBackgroundAutosave(int intervalSeconds = 30);
    void requestShutdown() noexcept;
    bool isShutdownRequested() const noexcept;
    void gracefulShutdown() noexcept;

    // Document session operations
    void newDocument(const std::string& title = "Untitled");
    Result<void> openDocument(const std::string& path);
    Result<void> saveDocument(const std::string& path = "");
    Result<void> closeDocument(bool forceDiscard = false);
    Result<std::size_t> importFile(const std::string& path, ImportFormat format);
    Result<void> exportFile(const std::string& path, ExportFormat format) const;

    // Tool invocation convenience
    Result<EntityId> useTool(const std::string& toolId, const ToolRequest& req);

    // Subsystem accessors
    Document& document() noexcept { return document_; }
    const Document& document() const noexcept { return document_; }
    UndoRedoStack& history() noexcept { return history_; }
    Whiteboard& whiteboard() noexcept { return whiteboard_; }
    ForceLayout& forceLayout() noexcept { return forceLayout_; }
    ToolManager& tools() noexcept { return tools_; }
    KnowledgeGraph knowledgeGraph() const { return KnowledgeGraph(document_); }

    bool hasShutdownCompleted() const noexcept { return shutdownCompleted_; }
    const std::string& recoveryPath() const noexcept { return recoveryPath_; }

    // Global signal flag updated safely by POSIX signal handler
    static std::atomic<bool> gSignalShutdown;
    static void handleSignal(int signum) noexcept;

private:
    void saveRecoverySnapshotIfDirty() noexcept;

    std::string recoveryPath_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::atomic<bool> shutdownRequested_{false};
    bool shutdownCompleted_{false};

    Document document_;
    UndoRedoStack history_;
    Whiteboard whiteboard_;
    ForceLayout forceLayout_;
    ToolManager tools_;

    // Declared last so destructor stops/joins background thread before member teardown.
    WorkerThread autosaveWorker_;
};

} // namespace graphboard
