#pragma once

#include <memory>
#include <string>
#include <vector>

#include "graphboard/document/Document.hpp"

namespace graphboard {

class ICommand {
public:
    virtual ~ICommand() = default;
    virtual std::string name() const = 0;
    virtual void execute(Document& doc) = 0;
    virtual void undo(Document& doc) = 0;
};

class UndoRedoStack {
public:
    explicit UndoRedoStack(std::size_t maxHistory = 200) : maxHistory_(maxHistory) {}

    void executeAndPush(std::unique_ptr<ICommand> cmd, Document& doc);
    void pushExecuted(std::unique_ptr<ICommand> cmd);

    bool canUndo() const noexcept { return !undoStack_.empty(); }
    bool canRedo() const noexcept { return !redoStack_.empty(); }
    bool undo(Document& doc);
    bool redo(Document& doc);
    void clear();

    std::size_t undoSize() const noexcept { return undoStack_.size(); }
    std::size_t redoSize() const noexcept { return redoStack_.size(); }

private:
    std::size_t maxHistory_;
    std::vector<std::unique_ptr<ICommand>> undoStack_;
    std::vector<std::unique_ptr<ICommand>> redoStack_;
};

// Concrete reversible commands
class AddNodeCommand : public ICommand {
public:
    explicit AddNodeCommand(Node node) : node_(std::move(node)) {}
    std::string name() const override { return "AddNode(" + nodeKindToString(node_.kind) + ")"; }
    void execute(Document& doc) override;
    void undo(Document& doc) override;
    EntityId insertedId() const noexcept { return node_.id; }
private:
    Node node_;
    bool idAssigned_{false};
};

class RemoveNodeCommand : public ICommand {
public:
    explicit RemoveNodeCommand(EntityId id) : id_(id) {}
    std::string name() const override { return "RemoveNode"; }
    void execute(Document& doc) override;
    void undo(Document& doc) override;
private:
    EntityId id_;
    Node savedNode_;
    std::vector<Edge> savedEdges_;
};

class EditNodeCommand : public ICommand {
public:
    EditNodeCommand(EntityId id, Node newState) : id_(id), newState_(std::move(newState)) {}
    std::string name() const override { return "EditNode"; }
    void execute(Document& doc) override;
    void undo(Document& doc) override;
private:
    EntityId id_;
    Node oldState_;
    Node newState_;
    bool captured_{false};
};

class MoveNodeCommand : public ICommand {
public:
    MoveNodeCommand(EntityId id, Vec2 newPos) : id_(id), newPos_(newPos) {}
    std::string name() const override { return "MoveNode"; }
    void execute(Document& doc) override;
    void undo(Document& doc) override;
private:
    EntityId id_;
    Vec2 oldPos_;
    Vec2 newPos_;
    bool captured_{false};
};

class AddEdgeCommand : public ICommand {
public:
    explicit AddEdgeCommand(Edge edge) : edge_(std::move(edge)) {}
    std::string name() const override { return "AddEdge"; }
    void execute(Document& doc) override;
    void undo(Document& doc) override;
    EntityId insertedId() const noexcept { return edge_.id; }
private:
    Edge edge_;
    bool idAssigned_{false};
};

class CompositeCommand : public ICommand {
public:
    explicit CompositeCommand(std::string label) : label_(std::move(label)) {}
    void add(std::unique_ptr<ICommand> cmd) { commands_.push_back(std::move(cmd)); }
    bool empty() const noexcept { return commands_.empty(); }
    std::string name() const override { return label_; }
    void execute(Document& doc) override;
    void undo(Document& doc) override;
private:
    std::string label_;
    std::vector<std::unique_ptr<ICommand>> commands_;
};

// RAII transaction: automatically commits into UndoRedoStack or rolls back on scope exit.
class ScopedTransaction {
public:
    ScopedTransaction(std::string label, Document& doc, UndoRedoStack& stack)
        : doc_(doc), stack_(stack), batch_(std::make_unique<CompositeCommand>(std::move(label))) {}

    ScopedTransaction(const ScopedTransaction&) = delete;
    ScopedTransaction& operator=(const ScopedTransaction&) = delete;

    ~ScopedTransaction() noexcept {
        if (!committed_ && !rolledBack_) {
            rollback();
        }
    }

    void run(std::unique_ptr<ICommand> cmd) {
        cmd->execute(doc_);
        batch_->add(std::move(cmd));
    }

    void commit() {
        if (committed_ || rolledBack_) return;
        if (!batch_->empty()) {
            stack_.pushExecuted(std::move(batch_));
        }
        committed_ = true;
    }

    void rollback() noexcept {
        if (committed_ || rolledBack_) return;
        try {
            if (batch_) batch_->undo(doc_);
        } catch (...) {
        }
        rolledBack_ = true;
    }

private:
    Document& doc_;
    UndoRedoStack& stack_;
    std::unique_ptr<CompositeCommand> batch_;
    bool committed_{false};
    bool rolledBack_{false};
};

} // namespace graphboard
