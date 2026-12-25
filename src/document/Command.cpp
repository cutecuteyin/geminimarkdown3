#include "graphboard/document/Command.hpp"

namespace graphboard {

void UndoRedoStack::executeAndPush(std::unique_ptr<ICommand> cmd, Document& doc) {
    if (!cmd) return;
    cmd->execute(doc);
    pushExecuted(std::move(cmd));
}

void UndoRedoStack::pushExecuted(std::unique_ptr<ICommand> cmd) {
    if (!cmd) return;
    redoStack_.clear();
    undoStack_.push_back(std::move(cmd));
    if (undoStack_.size() > maxHistory_) {
        undoStack_.erase(undoStack_.begin());
    }
}

bool UndoRedoStack::undo(Document& doc) {
    if (undoStack_.empty()) return false;
    auto cmd = std::move(undoStack_.back());
    undoStack_.pop_back();
    cmd->undo(doc);
    redoStack_.push_back(std::move(cmd));
    return true;
}

bool UndoRedoStack::redo(Document& doc) {
    if (redoStack_.empty()) return false;
    auto cmd = std::move(redoStack_.back());
    redoStack_.pop_back();
    cmd->execute(doc);
    undoStack_.push_back(std::move(cmd));
    return true;
}

void UndoRedoStack::clear() {
    undoStack_.clear();
    redoStack_.clear();
}

void AddNodeCommand::execute(Document& doc) {
    if (!idAssigned_) {
        node_.id = doc.addNode(node_);
        idAssigned_ = true;
    } else {
        doc.restoreNode(node_);
    }
}

void AddNodeCommand::undo(Document& doc) {
    doc.removeNode(node_.id);
}

void RemoveNodeCommand::execute(Document& doc) {
    if (const Node* n = doc.findNode(id_)) {
        savedNode_ = *n;
    }
    savedEdges_.clear();
    for (const Edge* e : doc.allEdges()) {
        if (e->source == id_ || e->target == id_) {
            savedEdges_.push_back(*e);
        }
    }
    doc.removeNode(id_);
}

void RemoveNodeCommand::undo(Document& doc) {
    if (savedNode_.id != kInvalidId) {
        doc.restoreNode(savedNode_);
        for (const Edge& e : savedEdges_) {
            doc.restoreEdge(e);
        }
    }
}

void EditNodeCommand::execute(Document& doc) {
    Node* n = doc.findNode(id_);
    if (!n) return;
    if (!captured_) {
        oldState_ = *n;
        newState_.id = id_;
        captured_ = true;
    }
    *n = newState_;
    doc.markDirty();
}

void EditNodeCommand::undo(Document& doc) {
    if (!captured_) return;
    if (Node* n = doc.findNode(id_)) {
        *n = oldState_;
        doc.markDirty();
    }
}

void MoveNodeCommand::execute(Document& doc) {
    Node* n = doc.findNode(id_);
    if (!n) return;
    if (!captured_) {
        oldPos_ = n->position;
        captured_ = true;
    }
    n->position = newPos_;
    doc.markDirty();
}

void MoveNodeCommand::undo(Document& doc) {
    if (!captured_) return;
    if (Node* n = doc.findNode(id_)) {
        n->position = oldPos_;
        doc.markDirty();
    }
}

void AddEdgeCommand::execute(Document& doc) {
    if (!idAssigned_) {
        edge_.id = doc.addEdge(edge_);
        idAssigned_ = true;
    } else {
        doc.restoreEdge(edge_);
    }
}

void AddEdgeCommand::undo(Document& doc) {
    doc.removeEdge(edge_.id);
}

void CompositeCommand::execute(Document& doc) {
    for (auto& cmd : commands_) {
        cmd->execute(doc);
    }
}

void CompositeCommand::undo(Document& doc) {
    for (auto it = commands_.rbegin(); it != commands_.rend(); ++it) {
        (*it)->undo(doc);
    }
}

} // namespace graphboard
