#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "graphboard/app/Application.hpp"
#include "graphboard/core/Logger.hpp"
#include "graphboard/core/Raii.hpp"

using namespace graphboard;
namespace fs = std::filesystem;

static std::string tmpPath(const std::string& name) {
    return (fs::temp_directory_path() / name).string();
}

namespace {

int gPassed = 0;

void check(bool cond, const std::string& msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        std::exit(1);
    }
    ++gPassed;
}

void testRaiiPrimitives() {
    bool cleaned = false;
    {
        auto guard = makeScopeExit([&cleaned]() { cleaned = true; });
        check(!cleaned, "ScopeExit must not run before scope exit");
    }
    check(cleaned, "ScopeExit must run deterministically on scope exit");

    // AtomicFileWriter rollback when destroyed without commit()
    const std::string rollbackPath = tmpPath("gb_test_rollback.txt");
    std::string tempPathStr;
    fs::remove(rollbackPath);
    {
        AtomicFileWriter writer(rollbackPath);
        check(writer.isOpen(), "AtomicFileWriter should open temp file");
        tempPathStr = writer.tempPath().string();
        check(writer.write("partial data"), "AtomicFileWriter should write");
        // No commit() called
    }
    check(!fs::exists(rollbackPath), "Uncommitted AtomicFileWriter must not create target file");
    check(!fs::exists(tempPathStr), "Uncommitted AtomicFileWriter must clean up temp file");

    // AtomicFileWriter commit
    {
        AtomicFileWriter writer(rollbackPath);
        check(writer.write("committed data"), "AtomicFileWriter write before commit");
        check(writer.commit(), "AtomicFileWriter commit should succeed");
    }
    check(fs::exists(rollbackPath), "Committed target file must exist");
    fs::remove(rollbackPath);
    std::cout << "[PASS] RAII primitives\n";
}

void testInsertToolsAndUndoRedo() {
    Application app(tmpPath("gb_test_recovery_1.json"));
    app.newDocument("Tools Test");

    ToolRequest textReq; textReq.title = "T1"; textReq.content = "Hello"; textReq.position = {10, 10};
    auto tId = app.useTool("insert_text", textReq);
    check(static_cast<bool>(tId), "InsertTextTool succeeds");

    ToolRequest noteReq; noteReq.title = "N1"; noteReq.content = "Note body"; noteReq.tags = {"arch"}; noteReq.position = {200, 10};
    auto nId = app.useTool("insert_note", noteReq);
    check(static_cast<bool>(nId), "InsertNoteTool succeeds");

    ToolRequest linkReq; linkReq.title = "L1"; linkReq.url = "https://example.com"; linkReq.position = {400, 10};
    auto lId = app.useTool("insert_link", linkReq);
    check(static_cast<bool>(lId), "InsertLinkTool succeeds");

    ToolRequest badLink; badLink.title = "Bad"; badLink.url = "";
    check(!app.useTool("insert_link", badLink), "InsertLinkTool rejects empty URL");

    ToolRequest grpReq; grpReq.title = "G1"; grpReq.targetIds = {tId.value(), nId.value()};
    auto gId = app.useTool("insert_group", grpReq);
    check(static_cast<bool>(gId), "InsertGroupTool succeeds");
    check(app.document().findNode(gId.value())->children.size() == 2, "Group contains 2 children");

    // Undo / Redo
    const std::size_t beforeUndo = app.document().nodeCount();
    check(app.history().undo(app.document()), "Undo should succeed");
    check(app.document().nodeCount() == beforeUndo - 1, "Undo removes last inserted node");
    check(app.history().redo(app.document()), "Redo should succeed");
    check(app.document().nodeCount() == beforeUndo, "Redo restores node");

    // ScopedTransaction rollback on destruction without commit
    const std::size_t countBeforeTx = app.document().nodeCount();
    {
        ScopedTransaction tx("AutoRollback", app.document(), app.history());
        Node temp; temp.kind = NodeKind::Text; temp.title = "Temp";
        tx.run(std::make_unique<AddNodeCommand>(temp));
        check(app.document().nodeCount() == countBeforeTx + 1, "Node visible inside tx");
    }
    check(app.document().nodeCount() == countBeforeTx, "Uncommitted ScopedTransaction rolls back");
    std::cout << "[PASS] Insert tools, Undo/Redo, ScopedTransaction\n";
}

void testOpenSaveCloseImportExport() {
    const std::string jsonPath = tmpPath("gb_test_doc.json");
    const std::string csvPath = tmpPath("gb_test_edges.csv");
    const std::string svgPath = tmpPath("gb_test_out.svg");
    const std::string dotPath = tmpPath("gb_test_out.dot");
    const std::string mdPath  = tmpPath("gb_test_out.md");
    auto cleanup = makeScopeExit([&]() {
        for (const auto& p : {jsonPath, csvPath, svgPath, dotPath, mdPath}) fs::remove(p);
    });

    Application app(tmpPath("gb_test_recovery_2.json"));
    app.newDocument("Persistence Test");
    auto idA = app.document().insertEntity("Alice", "Person", {0, 0});
    auto idB = app.document().insertEntity("Bob", "Person", {200, 50});
    Edge e; e.source = idA; e.target = idB; e.relation = "knows";
    app.document().addEdge(e);

    check(app.document().isDirty(), "Document is dirty after edit");
    check(!app.closeDocument(false), "Closing dirty doc without forceDiscard fails");
    check(static_cast<bool>(app.saveDocument(jsonPath)), "Save JSON succeeds");
    check(!app.document().isDirty(), "Document is clean after save");
    check(static_cast<bool>(app.closeDocument(false)), "Closing clean doc succeeds");
    check(app.document().isClosed(), "Document marked closed");

    check(static_cast<bool>(app.openDocument(jsonPath)), "Open JSON succeeds");
    check(app.document().nodeCount() == 2 && app.document().edgeCount() == 1, "Opened doc matches saved counts");

    // Import CSV
    {
        std::ofstream ofs(csvPath);
        ofs << "source,relation,target,weight\n";
        ofs << "Bob,works_at,Acme,2.0\n";
        ofs << "Acme,located_in,Sydney,1.0\n";
    }
    auto imp = app.importFile(csvPath, ImportFormat::CsvEdges);
    check(static_cast<bool>(imp) && imp.value() >= 4, "CSV import adds nodes and edges");

    // Export SVG / DOT / Markdown
    check(static_cast<bool>(app.exportFile(svgPath, ExportFormat::Svg)), "Export SVG succeeds");
    check(static_cast<bool>(app.exportFile(dotPath, ExportFormat::Dot)), "Export DOT succeeds");
    check(static_cast<bool>(app.exportFile(mdPath, ExportFormat::Markdown)), "Export MD succeeds");
    check(fs::file_size(svgPath) > 100, "SVG output non-empty");
    check(fs::file_size(dotPath) > 40, "DOT output non-empty");
    check(fs::file_size(mdPath) > 40, "MD output non-empty");
    std::cout << "[PASS] Open/Save/Close, Import (CSV), Export (JSON/SVG/DOT/MD)\n";
}

void testKnowledgeGraphAndForceLayout() {
    Application app(tmpPath("gb_test_recovery_3.json"));
    app.newDocument("KG & Layout");
    auto a = app.document().insertEntity("NodeA", "Concept", {100, 100});
    auto b = app.document().insertEntity("NodeB", "Concept", {102, 101}); // Nearly overlapping
    auto c = app.document().insertEntity("NodeC", "Concept", {105, 103});
    app.document().addEdge({0, a, b, "causes", 1.0, true, "#64748B", {}});
    app.document().addEdge({0, b, c, "causes", 1.0, true, "#64748B", {}});

    auto kg = app.knowledgeGraph();
    auto path = kg.shortestPath(a, c);
    check(path.size() == 3 && path[0] == a && path[1] == b && path[2] == c, "Shortest path A->B->C");
    auto hood = kg.kHopNeighborhood(a, 1);
    check(hood.size() == 2, "1-hop neighborhood of A has A and B");
    auto stats = kg.computeStats();
    check(stats.nodeCount == 3 && stats.edgeCount == 2 && stats.entityCount == 3, "Stats accurate");

    Vec2 beforeA = app.document().findNode(a)->position;
    Vec2 beforeB = app.document().findNode(b)->position;
    double distBefore = (beforeA - beforeB).length();
    int iters = app.forceLayout().run(app.document(), 60);
    check(iters > 0, "Force layout executed iterations");
    Vec2 afterA = app.document().findNode(a)->position;
    Vec2 afterB = app.document().findNode(b)->position;
    double distAfter = (afterA - afterB).length();
    check(distAfter > distBefore, "Force layout separates nearly overlapping nodes");
    std::cout << "[PASS] KnowledgeGraph analytics & ForceLayout\n";
}

void testWhiteboardAndGracefulShutdown() {
    const std::string recoveryFile = tmpPath("gb_test_graceful_recovery.json");
    fs::remove(recoveryFile);
    {
        Application app(recoveryFile);
        app.startBackgroundAutosave(10);
        auto a = app.document().insertText("Child", {50, 50});
        auto g = app.document().insertGroup("Group", {a});
        app.whiteboard().select(g);
        app.whiteboard().moveSelectionBy({100, 40});
        Vec2 childPos = app.document().findNode(a)->position;
        check(childPos.x == 150.0 && childPos.y == 90.0, "Moving group moves child together");

        // Hit test & viewport
        check(app.whiteboard().hitTest({160, 100}) == a, "Hit test returns top z-order child");
        app.whiteboard().panBy({20, -10});
        app.whiteboard().zoomAt({100, 100}, 2.0);
        Vec2 world = app.whiteboard().viewport().screenToWorld({100, 100});
        Vec2 screen = app.whiteboard().viewport().worldToScreen(world);
        check(std::abs(screen.x - 100.0) < 1e-6 && std::abs(screen.y - 100.0) < 1e-6, "Viewport round-trip");

        // Destructor triggers graceful shutdown with dirty document -> writes recovery file
    }
    check(fs::exists(recoveryFile), "Graceful shutdown must persist dirty document recovery snapshot");
    auto recovered = Persistence::open(recoveryFile);
    check(static_cast<bool>(recovered) && recovered.value().nodeCount() == 2, "Recovery file opens cleanly");
    fs::remove(recoveryFile);
    std::cout << "[PASS] Whiteboard & Graceful Shutdown recovery\n";
}

} // namespace

int main() {
    Logger::instance().setQuiet(true);
    testRaiiPrimitives();
    testInsertToolsAndUndoRedo();
    testOpenSaveCloseImportExport();
    testKnowledgeGraphAndForceLayout();
    testWhiteboardAndGracefulShutdown();
    std::cout << "\nALL TESTS PASSED (" << gPassed << " assertions).\n";
    return 0;
}
