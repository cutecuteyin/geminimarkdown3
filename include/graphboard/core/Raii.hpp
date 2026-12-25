#pragma once

#include <atomic>
#include <cstdint>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace graphboard {

// Generic RAII scope guard (executes cleanup deterministically on scope exit).
template <typename Fn>
class ScopeExit {
public:
    explicit ScopeExit(Fn&& fn) noexcept : fn_(std::forward<Fn>(fn)), active_(true) {}
    ScopeExit(ScopeExit&& other) noexcept
        : fn_(std::move(other.fn_)), active_(other.active_) {
        other.active_ = false;
    }
    ScopeExit(const ScopeExit&) = delete;
    ScopeExit& operator=(const ScopeExit&) = delete;
    ScopeExit& operator=(ScopeExit&&) = delete;

    ~ScopeExit() noexcept {
        if (active_) {
            try {
                fn_();
            } catch (...) {
                // Destructors must not throw.
            }
        }
    }

    void release() noexcept { active_ = false; }

private:
    Fn fn_;
    bool active_;
};

template <typename Fn>
ScopeExit<std::decay_t<Fn>> makeScopeExit(Fn&& fn) {
    return ScopeExit<std::decay_t<Fn>>(std::forward<Fn>(fn));
}

// RAII wrapper around C FILE* ensuring deterministic fclose.
class FileHandle {
public:
    FileHandle() noexcept = default;
    explicit FileHandle(std::FILE* fp) noexcept : fp_(fp) {}
    FileHandle(FileHandle&& other) noexcept : fp_(other.fp_) { other.fp_ = nullptr; }
    FileHandle& operator=(FileHandle&& other) noexcept {
        if (this != &other) {
            reset(other.fp_);
            other.fp_ = nullptr;
        }
        return *this;
    }
    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;

    ~FileHandle() noexcept { reset(nullptr); }

    std::FILE* get() const noexcept { return fp_; }
    explicit operator bool() const noexcept { return fp_ != nullptr; }

    void reset(std::FILE* fp = nullptr) noexcept {
        if (fp_) {
            std::fclose(fp_);
        }
        fp_ = fp;
    }

private:
    std::FILE* fp_{nullptr};
};

// RAII atomic file writer: writes to a sibling temp file, flushes, and
// atomically renames on commit(). If destroyed without commit(), removes temp file.
class AtomicFileWriter {
public:
    explicit AtomicFileWriter(std::filesystem::path targetPath)
        : targetPath_(std::move(targetPath)) {
        tempPath_ = targetPath_;
        tempPath_ += ".tmp." + std::to_string(reinterpret_cast<std::uintptr_t>(this));
        if (targetPath_.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(targetPath_.parent_path(), ec);
        }
#ifdef _WIN32
        std::FILE* fp = nullptr;
        if (_wfopen_s(&fp, tempPath_.c_str(), L"wb") == 0) {
            file_.reset(fp);
        }
#else
        file_.reset(std::fopen(tempPath_.c_str(), "wb"));
#endif
    }

    AtomicFileWriter(const AtomicFileWriter&) = delete;
    AtomicFileWriter& operator=(const AtomicFileWriter&) = delete;
    AtomicFileWriter(AtomicFileWriter&&) = default;
    AtomicFileWriter& operator=(AtomicFileWriter&&) = default;

    ~AtomicFileWriter() noexcept {
        if (!committed_) {
            file_.reset();
            std::error_code ec;
            std::filesystem::remove(tempPath_, ec);
        }
    }

    bool isOpen() const noexcept { return static_cast<bool>(file_); }

    bool write(const std::string& data) {
        if (!file_) return false;
        const std::size_t written = std::fwrite(data.data(), 1, data.size(), file_.get());
        return written == data.size();
    }

    bool commit() {
        if (!file_ || committed_) return false;
        if (std::fflush(file_.get()) != 0) return false;
        file_.reset(); // Close before rename
#ifdef _WIN32
        if (!MoveFileExW(tempPath_.c_str(), targetPath_.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            std::error_code ec;
            std::filesystem::remove(tempPath_, ec);
            return false;
        }
#else
        std::error_code ec;
        std::filesystem::rename(tempPath_, targetPath_, ec);
        if (ec) {
            std::filesystem::remove(tempPath_, ec);
            return false;
        }
#endif
        committed_ = true;
        return true;
    }

    const std::filesystem::path& tempPath() const noexcept { return tempPath_; }

private:
    std::filesystem::path targetPath_;
    std::filesystem::path tempPath_;
    FileHandle file_;
    bool committed_{false};
};

// RAII jthread-equivalent for C++17: automatically requests stop and joins on destruction.
class WorkerThread {
public:
    WorkerThread() = default;
    explicit WorkerThread(std::function<void(std::atomic<bool>&)> task) {
        start(std::move(task));
    }

    WorkerThread(const WorkerThread&) = delete;
    WorkerThread& operator=(const WorkerThread&) = delete;

    ~WorkerThread() noexcept { stopAndJoin(); }

    void start(std::function<void(std::atomic<bool>&)> task) {
        stopAndJoin();
        stopRequested_.store(false, std::memory_order_release);
        thread_ = std::thread([this, fn = std::move(task)]() {
            fn(stopRequested_);
        });
    }

    void requestStop() noexcept {
        stopRequested_.store(true, std::memory_order_release);
    }

    bool isStopRequested() const noexcept {
        return stopRequested_.load(std::memory_order_acquire);
    }

    void stopAndJoin() noexcept {
        requestStop();
        if (thread_.joinable()) {
            thread_.join();
        }
    }

private:
    std::atomic<bool> stopRequested_{false};
    std::thread thread_;
};

// RAII signal handler guard that restores the previous handler on destruction.
class SignalGuard {
public:
    using Handler = void (*)(int);

    SignalGuard(int signum, Handler handler) noexcept : signum_(signum) {
        previous_ = std::signal(signum_, handler);
    }

    SignalGuard(const SignalGuard&) = delete;
    SignalGuard& operator=(const SignalGuard&) = delete;
    SignalGuard(SignalGuard&&) = delete;
    SignalGuard& operator=(SignalGuard&&) = delete;

    ~SignalGuard() noexcept {
        if (previous_ != SIG_ERR) {
            std::signal(signum_, previous_);
        }
    }

private:
    int signum_;
    Handler previous_{SIG_ERR};
};

} // namespace graphboard
