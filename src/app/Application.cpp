#include "graphboard/app/Application.hpp"

#include <chrono>

#include "graphboard/core/Logger.hpp"

namespace graphboard {

std::atomic<bool> Application::gSignalShutdown{false};

void Application::handleSignal(int /*signum*/) noexcept {
    gSignalShutdown.store(true, std::memory_order_release);
}

Application::Application(std::string recoveryPath)
    : recoveryPath_(std::move(recoveryPath)),
      document_("Untitled"),
      history_(200),
      whiteboard_(document_, history_),
      forceLayout_(),
      tools_() {
    Logger::instance().info("GraphBoard Application initialized (RAII subsystems ready).");
}

Application::~Application() noexcept {
    gracefulShutdown();
}

void Application::startBackgroundAutosave(int intervalSeconds) {
    if (intervalSeconds <= 0) intervalSeconds = 30;
    autosaveWorker_.start([this, intervalSeconds](std::atomic<bool>& stopFlag) {
        while (!stopFlag.load(std::memory_order_acquire) && !isShutdownRequested()) {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait_for(lock, std::chrono::seconds(intervalSeconds), [this, &stopFlag]() {
                return stopFlag.load(std::memory_order_acquire) || isShutdownRequested();
            });
            if (stopFlag.load(std::memory_order_acquire) || isShutdownRequested()) break;
            if (document_.isDirty() && !document_.isClosed()) {
                auto res = Persistence::save(document_, recoveryPath_);
                if (res) {
                    Logger::instance().debug("Autosave recovery snapshot updated: " + recoveryPath_);
                }
            }
        }
    });
}

void Application::requestShutdown() noexcept {
    shutdownRequested_.store(true, std::memory_order_release);
    cv_.notify_all();
}

bool Application::isShutdownRequested() const noexcept {
    return shutdownRequested_.load(std::memory_order_acquire) ||
           gSignalShutdown.load(std::memory_order_acquire);
}

void Application::saveRecoverySnapshotIfDirty() noexcept {
    try {
        std::lock_guard<std::mutex> lock(mutex_);
        if (document_.isDirty() && !document_.isClosed() && !recoveryPath_.empty()) {
            const std::string json = Persistence::serializeJson(document_);
            AtomicFileWriter writer(recoveryPath_);
            if (writer.isOpen() && writer.write(json) && writer.commit()) {
                Logger::instance().warn("Unsaved changes preserved to recovery file: " + recoveryPath_);
            }
        }
    } catch (...) {
        // Never allow exceptions to escape graceful shutdown / destructor.
    }
}

void Application::gracefulShutdown() noexcept {
    if (shutdownCompleted_) return;
    requestShutdown();
    autosaveWorker_.stopAndJoin();
    saveRecoverySnapshotIfDirty();
    shutdownCompleted_ = true;
    Logger::instance().info("GraphBoard graceful shutdown complete.");
}

void Application::newDocument(const std::string& title) {
    std::lock_guard<std::mutex> lock(mutex_);
    document_ = Document(title);
    history_.clear();
    whiteboard_.clearSelection();
    whiteboard_.resetView();
}

Result<void> Application::openDocument(const std::string& path) {
    auto res = Persistence::open(path);
    if (!res) return Result<void>::err(res.error());
    std::lock_guard<std::mutex> lock(mutex_);
    document_ = std::move(res.value());
    history_.clear();
    whiteboard_.clearSelection();
    whiteboard_.resetView();
    return Result<void>::ok();
}

Result<void> Application::saveDocument(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    return Persistence::save(document_, path);
}

Result<void> Application::closeDocument(bool forceDiscard) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto res = Persistence::close(document_, forceDiscard);
    if (res) {
        history_.clear();
        whiteboard_.clearSelection();
    }
    return res;
}

Result<std::size_t> Application::importFile(const std::string& path, ImportFormat format) {
    std::lock_guard<std::mutex> lock(mutex_);
    return Persistence::importFromFile(document_, path, format);
}

Result<void> Application::exportFile(const std::string& path, ExportFormat format) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return Persistence::exportToFile(document_, path, format);
}

Result<EntityId> Application::useTool(const std::string& toolId, const ToolRequest& req) {
    std::lock_guard<std::mutex> lock(mutex_);
    ToolContext ctx{document_, whiteboard_, history_, forceLayout_};
    return tools_.invoke(toolId, ctx, req);
}

} // namespace graphboard
