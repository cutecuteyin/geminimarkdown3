#include <csignal>
#include <iostream>
#include <string>

#include "graphboard/app/Application.hpp"
#include "graphboard/core/Logger.hpp"
#include "graphboard/core/Raii.hpp"
#include "graphboard/gui/Win32Gui.hpp"

using namespace graphboard;

namespace {

void runDemo(Application& app) {
    app.newDocument("AI 知识图谱与白板演示");

    ToolRequest e1; e1.title = "C++17"; e1.entityType = "Language"; e1.position = {100, 100};
    ToolRequest e2; e2.title = "RAII"; e2.entityType = "Pattern"; e2.position = {320, 120};
    ToolRequest e3; e3.title = "Graceful Shutdown"; e3.entityType = "Architecture"; e3.position = {540, 180};

    auto id1 = app.useTool("insert_entity", e1).value();
    auto id2 = app.useTool("insert_entity", e2).value();
    auto id3 = app.useTool("insert_entity", e3).value();

    ToolRequest textReq;
    textReq.title = "核心理念";
    textReq.content = "资源获取即初始化，析构确定性释放";
    textReq.position = {120, 300};
    auto textId = app.useTool("insert_text", textReq).value();

    ToolRequest noteReq;
    noteReq.title = "工程规范笔记";
    noteReq.content = "严禁裸指针所有权；使用 AtomicFileWriter 防止半写损坏。";
    noteReq.tags = {"RAII", "C++", "Safety"};
    noteReq.position = {360, 310};
    auto noteId = app.useTool("insert_note", noteReq).value();

    ToolRequest linkReq;
    linkReq.title = "ISO C++ Core Guidelines";
    linkReq.url = "https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines";
    linkReq.content = "权威 C++ 开发规范参考";
    linkReq.position = {620, 320};
    auto linkId = app.useTool("insert_link", linkReq).value();

    ToolRequest grpReq;
    grpReq.title = "核心概念分组";
    grpReq.targetIds = {id1, id2, textId, noteId};
    app.useTool("insert_group", grpReq);

    ToolRequest edge1; edge1.sourceId = id1; edge1.targetId = id2; edge1.relation = "enables";
    ToolRequest edge2; edge2.sourceId = id2; edge2.targetId = id3; edge2.relation = "guarantees";
    ToolRequest edge3; edge3.sourceId = noteId; edge3.targetId = linkId; edge3.relation = "references";
    app.useTool("connect_edge", edge1);
    app.useTool("connect_edge", edge2);
    app.useTool("connect_edge", edge3);

    ToolRequest layoutReq;
    layoutReq.iterations = 80;
    app.useTool("force_layout", layoutReq);

    const auto stats = app.knowledgeGraph().computeStats();
    std::cout << "=== GraphBoard Demo Complete ===\n"
              << "Nodes: " << stats.nodeCount
              << " | Edges: " << stats.edgeCount
              << " | Groups: " << stats.groupCount
              << " | Entities: " << stats.entityCount << "\n";

    auto path = app.knowledgeGraph().shortestPath(id1, id3);
    std::cout << "Shortest path C++17 -> Graceful Shutdown hops: "
              << (path.empty() ? 0 : path.size() - 1) << "\n";

    app.saveDocument("demo_graphboard.json");
    app.exportFile("demo_graphboard.svg", ExportFormat::Svg);
    app.exportFile("demo_graphboard.dot", ExportFormat::Dot);
    app.exportFile("demo_graphboard.md", ExportFormat::Markdown);
    std::cout << "Saved: demo_graphboard.json, .svg, .dot, .md\n";
}

} // namespace

int main(int argc, char* argv[]) {
    SignalGuard sigIntGuard(SIGINT, Application::handleSignal);
    SignalGuard sigTermGuard(SIGTERM, Application::handleSignal);

    Application app(".graphboard_recovery.json");
    app.startBackgroundAutosave(30);
    ScopeExit shutdownGuard([&app]() { app.gracefulShutdown(); });

    const std::string arg1 = (argc > 1) ? std::string(argv[1]) : "";
    if (arg1 == "--demo") {
        runDemo(app);
        return 0;
    }

#ifdef _WIN32
    if (arg1 != "--cli") {
        return runWin32Gui(app);
    }
#endif

    std::cout << "GraphBoard C++17 CLI (type 'help' for commands, 'quit' for graceful shutdown)\n";
    std::string cmd;
    while (!app.isShutdownRequested()) {
        std::cout << "graphboard> " << std::flush;
        if (!std::getline(std::cin, cmd)) break;
        if (cmd == "quit" || cmd == "exit") {
            app.requestShutdown();
            break;
        } else if (cmd == "help") {
            std::cout << "Commands: demo | stats | tools | save <path> | open <path> | "
                         "export-svg <path> | export-dot <path> | export-md <path> | "
                         "undo | redo | layout | close | quit\n";
        } else if (cmd == "demo") {
            runDemo(app);
        } else if (cmd == "tools") {
            for (const auto& t : app.tools().listTools()) std::cout << "  - " << t << "\n";
        } else if (cmd == "stats") {
            auto s = app.knowledgeGraph().computeStats();
            std::cout << "Nodes=" << s.nodeCount << " Edges=" << s.edgeCount
                      << " Groups=" << s.groupCount << " AvgDeg=" << s.averageDegree << "\n";
        } else if (cmd == "undo") {
            std::cout << (app.history().undo(app.document()) ? "Undone.\n" : "Nothing to undo.\n");
        } else if (cmd == "redo") {
            std::cout << (app.history().redo(app.document()) ? "Redone.\n" : "Nothing to redo.\n");
        } else if (cmd == "layout") {
            ToolRequest req; req.iterations = 80;
            app.useTool("force_layout", req);
            std::cout << "Force-directed layout updated.\n";
        } else if (cmd == "close") {
            auto r = app.closeDocument(false);
            std::cout << (r ? "Closed.\n" : ("Close refused: " + r.error() + "\n"));
        } else if (cmd.rfind("save ", 0) == 0) {
            auto r = app.saveDocument(cmd.substr(5));
            std::cout << (r ? "Saved.\n" : ("Error: " + r.error() + "\n"));
        } else if (cmd.rfind("open ", 0) == 0) {
            auto r = app.openDocument(cmd.substr(5));
            std::cout << (r ? "Opened.\n" : ("Error: " + r.error() + "\n"));
        } else if (cmd.rfind("export-svg ", 0) == 0) {
            auto r = app.exportFile(cmd.substr(11), ExportFormat::Svg);
            std::cout << (r ? "Exported SVG.\n" : ("Error: " + r.error() + "\n"));
        } else if (cmd.rfind("export-dot ", 0) == 0) {
            auto r = app.exportFile(cmd.substr(11), ExportFormat::Dot);
            std::cout << (r ? "Exported DOT.\n" : ("Error: " + r.error() + "\n"));
        } else if (cmd.rfind("export-md ", 0) == 0) {
            auto r = app.exportFile(cmd.substr(10), ExportFormat::Markdown);
            std::cout << (r ? "Exported Markdown.\n" : ("Error: " + r.error() + "\n"));
        } else if (!cmd.empty()) {
            std::cout << "Unknown command. Type 'help'.\n";
        }
    }
    return 0;
}
