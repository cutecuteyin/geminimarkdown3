#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "graphboard/gui/Win32Gui.hpp"
#include "graphboard/core/Logger.hpp"

namespace graphboard {

namespace {

// Control IDs
enum ControlId : int {
    ID_BTN_NEW = 1001,
    ID_BTN_OPEN,
    ID_BTN_SAVE,
    ID_BTN_CLOSE_DOC,
    ID_BTN_IMPORT_JSON,
    ID_BTN_IMPORT_CSV,
    ID_BTN_EXPORT_SVG,
    ID_BTN_EXPORT_DOT,
    ID_BTN_EXPORT_MD,
    ID_BTN_UNDO,
    ID_BTN_REDO,
    ID_BTN_LAYOUT_RUN,
    ID_BTN_PANE_2,
    ID_BTN_PANE_3,
    ID_BTN_PANE_4,

    // Left pane (Tools & Outline)
    ID_BTN_ADD_TEXT = 1101,
    ID_BTN_ADD_NOTE,
    ID_BTN_ADD_LINK,
    ID_BTN_ADD_GROUP,
    ID_BTN_ADD_ENTITY,
    ID_BTN_ADD_EDGE,
    ID_LIST_NODES,

    // Right inspector pane
    ID_EDIT_TITLE = 1201,
    ID_EDIT_CONTENT,
    ID_EDIT_URL,
    ID_EDIT_TYPE,
    ID_EDIT_TAGS,
    ID_BTN_APPLY_EDIT,
    ID_BTN_DELETE_NODE,
    ID_BTN_TOGGLE_PIN,
    ID_BTN_DEMO_LOAD,

    // Analytics / Log pane (Pane 4)
    ID_COMBO_PATH_FROM = 1301,
    ID_COMBO_PATH_TO,
    ID_BTN_CALC_PATH,
    ID_EDIT_ANALYTICS,
    ID_EDIT_LOG,

    ID_CANVAS = 1401
};

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], needed);
    return out;
}

std::string wideToUtf8(const std::wstring& ws) {
    if (ws.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), &out[0], needed, nullptr, nullptr);
    return out;
}

std::string getWindowTextUtf8(HWND hwnd) {
    int len = GetWindowTextLengthW(hwnd);
    if (len <= 0) return {};
    std::wstring buf(static_cast<std::size_t>(len) + 1, L'\0');
    GetWindowTextW(hwnd, &buf[0], len + 1);
    buf.resize(static_cast<std::size_t>(len));
    return wideToUtf8(buf);
}

void setWindowTextUtf8(HWND hwnd, const std::string& text) {
    if (!hwnd) return;
    SetWindowTextW(hwnd, utf8ToWide(text).c_str());
}

COLORREF parseHexColor(const std::string& hex, COLORREF fallback) {
    if (hex.size() == 7 && hex[0] == '#') {
        try {
            unsigned long v = std::stoul(hex.substr(1), nullptr, 16);
            return RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
        } catch (...) {
        }
    }
    return fallback;
}

std::string joinTags(const std::vector<std::string>& tags) {
    std::string out;
    for (std::size_t i = 0; i < tags.size(); ++i) {
        if (i > 0) out += ", ";
        out += tags[i];
    }
    return out;
}

std::vector<std::string> splitTags(const std::string& raw) {
    std::vector<std::string> out;
    std::stringstream ss(raw);
    std::string item;
    while (std::getline(ss, item, ',')) {
        auto start = item.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) continue;
        auto end = item.find_last_not_of(" \t\r\n");
        out.push_back(item.substr(start, end - start + 1));
    }
    return out;
}

struct GuiState {
    Application* app{nullptr};
    HWND mainWnd{nullptr};
    HWND canvasWnd{nullptr};
    HFONT uiFont{nullptr};
    HFONT titleFont{nullptr};

    // Layout mode: 2, 3, or 4 panes
    int paneCount{4};

    // Resizable pane ratios / pixel widths
    int leftPaneW{220};
    int rightPaneW{260};
    int farRightPaneW{270};
    int activeSplitter{0}; // 0=none, 1=left|canvas, 2=canvas|right, 3=right|farRight
    static constexpr int kSplitterW = 6;
    static constexpr int kToolbarH = 44;
    static constexpr int kMinPaneW = 150;
    static constexpr int kMinCanvasW = 240;

    // Splitter rects in mainWnd client coordinates
    RECT splitRect1{0, 0, 0, 0};
    RECT splitRect2{0, 0, 0, 0};
    RECT splitRect3{0, 0, 0, 0};

    // Child controls
    std::vector<HWND> toolbarBtns;

    // Pane 1 controls (Tools & Outline)
    HWND lblTools{nullptr}, btnAddText{nullptr}, btnAddNote{nullptr}, btnAddLink{nullptr};
    HWND btnAddGroup{nullptr}, btnAddEntity{nullptr}, btnAddEdge{nullptr}, btnDemoLoad{nullptr};
    HWND lblOutline{nullptr}, listNodes{nullptr};
    std::vector<EntityId> listNodeIds;

    // Pane 3 controls (Inspector)
    HWND lblInspector{nullptr};
    HWND lblTitle{nullptr}, editTitle{nullptr};
    HWND lblContent{nullptr}, editContent{nullptr};
    HWND lblUrl{nullptr}, editUrl{nullptr};
    HWND lblType{nullptr}, editType{nullptr};
    HWND lblTags{nullptr}, editTags{nullptr};
    HWND btnApplyEdit{nullptr}, btnDeleteNode{nullptr}, btnTogglePin{nullptr};

    // Pane 4 controls (Analytics & Log)
    HWND lblAnalytics{nullptr}, editAnalytics{nullptr};
    HWND lblPath{nullptr}, comboFrom{nullptr}, comboTo{nullptr}, btnCalcPath{nullptr};
    HWND lblLog{nullptr}, editLog{nullptr};
    std::vector<EntityId> comboIds;
    std::string logBuffer;

    // Canvas mouse interaction
    bool draggingNode{false};
    bool panningView{false};
    POINT lastMouse{0, 0};
    EntityId dragNodeId{kInvalidId};
    EntityId selectedId{kInvalidId};
    std::vector<EntityId> highlightedPath;

    void appendLog(const std::string& msg) {
        logBuffer += msg + "\r\n";
        if (logBuffer.size() > 8000) {
            logBuffer = logBuffer.substr(logBuffer.size() - 6000);
        }
        if (editLog) {
            setWindowTextUtf8(editLog, logBuffer);
            SendMessageW(editLog, EM_SETSEL, static_cast<WPARAM>(-1), static_cast<LPARAM>(-1));
            SendMessageW(editLog, EM_SCROLLCARET, 0, 0);
        }
    }

    void populateDemo() {
        app->newDocument("GraphBoard 知识图谱演示");
        ToolRequest e1; e1.title = "C++17"; e1.entityType = "语言"; e1.position = {60, 80};
        ToolRequest e2; e2.title = "RAII"; e2.entityType = "设计模式"; e2.position = {300, 90};
        ToolRequest e3; e3.title = "优雅停机"; e3.entityType = "架构"; e3.position = {540, 150};

        auto id1 = app->useTool("insert_entity", e1).value();
        auto id2 = app->useTool("insert_entity", e2).value();
        auto id3 = app->useTool("insert_entity", e3).value();

        ToolRequest tReq; tReq.title = "核心理念"; tReq.content = "资源获取即初始化"; tReq.position = {70, 240};
        auto tid = app->useTool("insert_text", tReq).value();

        ToolRequest nReq; nReq.title = "工程笔记"; nReq.content = "支持 2/3/4 栏可拖拽缩放 GUI"; nReq.tags = {"RAII", "GUI"}; nReq.position = {310, 250};
        auto nid = app->useTool("insert_note", nReq).value();

        ToolRequest lReq; lReq.title = "C++ 核心规范"; lReq.url = "https://isocpp.github.io/CppCoreGuidelines"; lReq.content = "ISO C++ 权威规范"; lReq.position = {560, 290};
        auto lid = app->useTool("insert_link", lReq).value();

        ToolRequest gReq; gReq.title = "核心概念分组"; gReq.targetIds = {id1, id2, tid, nid};
        app->useTool("insert_group", gReq);

        ToolRequest edge1; edge1.sourceId = id1; edge1.targetId = id2; edge1.relation = "支持";
        ToolRequest edge2; edge2.sourceId = id2; edge2.targetId = id3; edge2.relation = "保障";
        ToolRequest edge3; edge3.sourceId = nid; edge3.targetId = lid; edge3.relation = "引用";
        app->useTool("connect_edge", edge1);
        app->useTool("connect_edge", edge2);
        app->useTool("connect_edge", edge3);

        selectedId = id2;
        app->whiteboard().select(id2);
        highlightedPath = app->knowledgeGraph().shortestPath(id1, id3);
        appendLog("[DEMO] 已加载演示图谱（7节点 / 3关系边 / 1分组）");
        refreshAll();
    }

    void refreshInspector() {
        const Node* n = (selectedId != kInvalidId) ? app->document().findNode(selectedId) : nullptr;
        if (!n) {
            setWindowTextUtf8(editTitle, "");
            setWindowTextUtf8(editContent, "");
            setWindowTextUtf8(editUrl, "");
            setWindowTextUtf8(editType, "");
            setWindowTextUtf8(editTags, "");
            setWindowTextUtf8(btnTogglePin, "固定节点 (Pin)");
            return;
        }
        setWindowTextUtf8(editTitle, n->title);
        setWindowTextUtf8(editContent, n->content);
        setWindowTextUtf8(editUrl, n->url);
        setWindowTextUtf8(editType, n->entityType);
        setWindowTextUtf8(editTags, joinTags(n->tags));
        setWindowTextUtf8(btnTogglePin, n->pinned ? "取消固定 (Unpin)" : "固定节点 (Pin)");
    }

    void refreshOutlineAndAnalytics() {
        if (listNodes) {
            SendMessageW(listNodes, LB_RESETCONTENT, 0, 0);
            listNodeIds.clear();
            int selIdx = -1;
            for (const Node* n : app->document().allNodes()) {
                std::string label = "[" + nodeKindToString(n->kind) + "] " + n->title;
                SendMessageW(listNodes, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(utf8ToWide(label).c_str()));
                if (n->id == selectedId) selIdx = static_cast<int>(listNodeIds.size());
                listNodeIds.push_back(n->id);
            }
            if (selIdx >= 0) SendMessageW(listNodes, LB_SETCURSEL, selIdx, 0);
        }

        if (comboFrom && comboTo) {
            SendMessageW(comboFrom, CB_RESETCONTENT, 0, 0);
            SendMessageW(comboTo, CB_RESETCONTENT, 0, 0);
            comboIds.clear();
            for (const Node* n : app->document().allNodes()) {
                if (n->kind == NodeKind::Group) continue;
                std::wstring label = utf8ToWide(n->title);
                SendMessageW(comboFrom, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
                SendMessageW(comboTo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
                comboIds.push_back(n->id);
            }
            if (!comboIds.empty()) {
                SendMessageW(comboFrom, CB_SETCURSEL, 0, 0);
                SendMessageW(comboTo, CB_SETCURSEL, comboIds.size() > 1 ? comboIds.size() - 1 : 0, 0);
            }
        }

        if (editAnalytics) {
            auto stats = app->knowledgeGraph().computeStats();
            std::ostringstream oss;
            oss << "文档: " << app->document().title()
                << (app->document().isDirty() ? " *" : "") << "\r\n";
            oss << "节点总数: " << stats.nodeCount
                << " | 边总数: " << stats.edgeCount << "\r\n";
            oss << "分组: " << stats.groupCount
                << " | 实体: " << stats.entityCount << "\r\n";
            oss << "平均度: " << std::fixed << std::setprecision(2) << stats.averageDegree
                << " | 最大度: " << stats.maxDegree << "\r\n";
            if (!highlightedPath.empty()) {
                oss << "高亮路径 (" << (highlightedPath.size() > 0 ? highlightedPath.size() - 1 : 0) << " 跳): ";
                for (std::size_t i = 0; i < highlightedPath.size(); ++i) {
                    if (i > 0) oss << " -> ";
                    const Node* pn = app->document().findNode(highlightedPath[i]);
                    oss << (pn ? pn->title : std::to_string(highlightedPath[i]));
                }
                oss << "\r\n";
            }
            setWindowTextUtf8(editAnalytics, oss.str());
        }
    }

    void refreshAll() {
        refreshOutlineAndAnalytics();
        refreshInspector();
        if (canvasWnd) InvalidateRect(canvasWnd, nullptr, FALSE);
        std::wstring caption = L"GraphBoard C++17 — " + utf8ToWide(app->document().title()) +
                               (app->document().isDirty() ? L" *" : L"") +
                               L" [" + std::to_wstring(paneCount) + L"栏]";
        SetWindowTextW(mainWnd, caption.c_str());
    }

    void showPane(HWND h, bool visible) {
        if (h) ShowWindow(h, visible ? SW_SHOW : SW_HIDE);
    }

    void layoutChildren() {
        RECT rc{};
        GetClientRect(mainWnd, &rc);
        const int totalW = rc.right - rc.left;
        const int totalH = rc.bottom - rc.top;

        // Top toolbar
        int bx = 8;
        auto placeBtn = [&](HWND h, int w) {
            MoveWindow(h, bx, 8, w, 28, TRUE);
            bx += w + 4;
        };
        const int widths[] = {52, 52, 52, 52, 74, 68, 72, 72, 68, 52, 52, 78, 46, 46, 46};
        for (std::size_t i = 0; i < toolbarBtns.size() && i < sizeof(widths)/sizeof(widths[0]); ++i) {
            placeBtn(toolbarBtns[i], widths[i]);
        }

        const int bodyY = kToolbarH;
        const int bodyH = std::max(100, totalH - bodyY);

        const bool showLeft = (paneCount >= 3);
        const bool showRight = true;
        const bool showFarRight = (paneCount >= 4);

        int lW = showLeft ? std::max(kMinPaneW, leftPaneW) : 0;
        int rW = showRight ? std::max(kMinPaneW, rightPaneW) : 0;
        int fW = showFarRight ? std::max(kMinPaneW, farRightPaneW) : 0;
        int splittersTotal = (showLeft ? kSplitterW : 0) + (showRight ? kSplitterW : 0) + (showFarRight ? kSplitterW : 0);

        // Shrink panes proportionally if window is narrow
        int canvasW = totalW - lW - rW - fW - splittersTotal;
        if (canvasW < kMinCanvasW) {
            int deficit = kMinCanvasW - canvasW;
            if (showFarRight && fW > kMinPaneW) {
                int take = std::min(deficit, fW - kMinPaneW); fW -= take; deficit -= take;
            }
            if (deficit > 0 && showRight && rW > kMinPaneW) {
                int take = std::min(deficit, rW - kMinPaneW); rW -= take; deficit -= take;
            }
            if (deficit > 0 && showLeft && lW > kMinPaneW) {
                int take = std::min(deficit, lW - kMinPaneW); lW -= take;
            }
            canvasW = std::max(100, totalW - lW - rW - fW - splittersTotal);
        }

        int x = 0;
        // Pane 1: Tools & Outline
        if (showLeft) {
            int px = x + 8, pw = lW - 16, py = bodyY + 8;
            MoveWindow(lblTools, px, py, pw, 20, TRUE); py += 22;
            MoveWindow(btnAddText, px, py, pw, 26, TRUE); py += 30;
            MoveWindow(btnAddNote, px, py, pw, 26, TRUE); py += 30;
            MoveWindow(btnAddLink, px, py, pw, 26, TRUE); py += 30;
            MoveWindow(btnAddGroup, px, py, pw, 26, TRUE); py += 30;
            MoveWindow(btnAddEntity, px, py, pw, 26, TRUE); py += 30;
            MoveWindow(btnAddEdge, px, py, pw, 26, TRUE); py += 30;
            MoveWindow(btnDemoLoad, px, py, pw, 26, TRUE); py += 34;
            MoveWindow(lblOutline, px, py, pw, 20, TRUE); py += 22;
            MoveWindow(listNodes, px, py, pw, std::max(40, bodyY + bodyH - py - 8), TRUE);
            x += lW;
            splitRect1 = {x, bodyY, x + kSplitterW, bodyY + bodyH};
            x += kSplitterW;
        } else {
            splitRect1 = {0, 0, 0, 0};
        }

        for (HWND h : {lblTools, btnAddText, btnAddNote, btnAddLink, btnAddGroup, btnAddEntity, btnAddEdge, btnDemoLoad, lblOutline, listNodes}) {
            showPane(h, showLeft);
        }

        // Pane 2: Canvas
        MoveWindow(canvasWnd, x, bodyY, canvasW, bodyH, TRUE);
        x += canvasW;

        splitRect2 = {x, bodyY, x + kSplitterW, bodyY + bodyH};
        x += kSplitterW;

        // Pane 3: Inspector
        {
            int px = x + 8, pw = rW - 16, py = bodyY + 8;
            MoveWindow(lblInspector, px, py, pw, 20, TRUE); py += 24;
            MoveWindow(lblTitle, px, py, pw, 18, TRUE); py += 18;
            MoveWindow(editTitle, px, py, pw, 24, TRUE); py += 30;
            MoveWindow(lblContent, px, py, pw, 18, TRUE); py += 18;
            MoveWindow(editContent, px, py, pw, 88, TRUE); py += 94;
            MoveWindow(lblUrl, px, py, pw, 18, TRUE); py += 18;
            MoveWindow(editUrl, px, py, pw, 24, TRUE); py += 30;
            MoveWindow(lblType, px, py, pw, 18, TRUE); py += 18;
            MoveWindow(editType, px, py, pw, 24, TRUE); py += 30;
            MoveWindow(lblTags, px, py, pw, 18, TRUE); py += 18;
            MoveWindow(editTags, px, py, pw, 24, TRUE); py += 34;
            MoveWindow(btnApplyEdit, px, py, pw, 28, TRUE); py += 34;
            MoveWindow(btnTogglePin, px, py, pw, 26, TRUE); py += 32;
            MoveWindow(btnDeleteNode, px, py, pw, 26, TRUE);
            x += rW;
        }

        // Pane 4: Knowledge Graph Analytics & Log
        if (showFarRight) {
            splitRect3 = {x, bodyY, x + kSplitterW, bodyY + bodyH};
            x += kSplitterW;
            int px = x + 8, pw = fW - 16, py = bodyY + 8;
            MoveWindow(lblAnalytics, px, py, pw, 20, TRUE); py += 22;
            MoveWindow(editAnalytics, px, py, pw, 108, TRUE); py += 116;
            MoveWindow(lblPath, px, py, pw, 18, TRUE); py += 20;
            MoveWindow(comboFrom, px, py, (pw - 6) / 2, 180, TRUE);
            MoveWindow(comboTo, px + (pw - 6) / 2 + 6, py, (pw - 6) / 2, 180, TRUE);
            py += 28;
            MoveWindow(btnCalcPath, px, py, pw, 26, TRUE); py += 34;
            MoveWindow(lblLog, px, py, pw, 18, TRUE); py += 20;
            MoveWindow(editLog, px, py, pw, std::max(40, bodyY + bodyH - py - 8), TRUE);
        } else {
            splitRect3 = {0, 0, 0, 0};
        }

        for (HWND h : {lblAnalytics, editAnalytics, lblPath, comboFrom, comboTo, btnCalcPath, lblLog, editLog}) {
            showPane(h, showFarRight);
        }

        InvalidateRect(mainWnd, nullptr, TRUE);
    }

    std::string pickOpenFile(const wchar_t* filter) {
        wchar_t fileBuf[MAX_PATH] = {0};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = mainWnd;
        ofn.lpstrFilter = filter;
        ofn.lpstrFile = fileBuf;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&ofn)) return wideToUtf8(fileBuf);
        return {};
    }

    std::string pickSaveFile(const wchar_t* filter, const wchar_t* defExt) {
        wchar_t fileBuf[MAX_PATH] = {0};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = mainWnd;
        ofn.lpstrFilter = filter;
        ofn.lpstrFile = fileBuf;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = defExt;
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (GetSaveFileNameW(&ofn)) return wideToUtf8(fileBuf);
        return {};
    }
};

GuiState* gState = nullptr;

bool ptInRect(const RECT& r, int x, int y) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

void drawArrow(HDC hdc, int x1, int y1, int x2, int y2, COLORREF color, bool highlighted) {
    HPEN pen = CreatePen(PS_SOLID, highlighted ? 3 : 2, color);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    MoveToEx(hdc, x1, y1, nullptr);
    LineTo(hdc, x2, y2);

    double angle = std::atan2(static_cast<double>(y2 - y1), static_cast<double>(x2 - x1));
    double len = 10.0;
    int mx = (x1 + x2 * 2) / 3;
    int my = (y1 + y2 * 2) / 3;
    POINT tri[3];
    tri[0] = {mx, my};
    tri[1] = {static_cast<int>(mx - len * std::cos(angle - 0.45)), static_cast<int>(my - len * std::sin(angle - 0.45))};
    tri[2] = {static_cast<int>(mx - len * std::cos(angle + 0.45)), static_cast<int>(my - len * std::sin(angle + 0.45))};
    HBRUSH br = CreateSolidBrush(color);
    HGDIOBJ oldBr = SelectObject(hdc, br);
    Polygon(hdc, tri, 3);
    SelectObject(hdc, oldBr);
    DeleteObject(br);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);
}

bool isEdgeInHighlightedPath(const GuiState& st, EntityId s, EntityId t) {
    for (std::size_t i = 0; i + 1 < st.highlightedPath.size(); ++i) {
        if ((st.highlightedPath[i] == s && st.highlightedPath[i + 1] == t) ||
            (st.highlightedPath[i] == t && st.highlightedPath[i + 1] == s)) {
            return true;
        }
    }
    return false;
}

LRESULT CALLBACK CanvasWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (!gState || !gState->app) return DefWindowProcW(hwnd, msg, wp, lp);
    auto& st = *gState;
    auto& wb = st.app->whiteboard();
    auto& doc = st.app->document();

    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;

            // Double-buffered GDI render (flicker-free)
            HDC memDC = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
            HGDIOBJ oldBmp = SelectObject(memDC, bmp);

            HBRUSH bgBrush = CreateSolidBrush(RGB(248, 250, 252));
            FillRect(memDC, &rc, bgBrush);
            DeleteObject(bgBrush);

            // Subtle dot grid
            const double step = 32.0 * wb.viewport().zoom;
            if (step >= 10.0) {
                int ox = static_cast<int>(std::fmod(wb.viewport().pan.x, step));
                int oy = static_cast<int>(std::fmod(wb.viewport().pan.y, step));
                if (ox < 0) ox += static_cast<int>(step);
                if (oy < 0) oy += static_cast<int>(step);
                for (int gx = ox; gx < w; gx += static_cast<int>(step)) {
                    for (int gy = oy; gy < h; gy += static_cast<int>(step)) {
                        SetPixel(memDC, gx, gy, RGB(203, 213, 225));
                    }
                }
            }

            SetBkMode(memDC, TRANSPARENT);
            HGDIOBJ oldFont = SelectObject(memDC, st.uiFont);

            auto nodes = doc.allNodes();
            // 1) Groups
            for (const Node* n : nodes) {
                if (n->kind != NodeKind::Group) continue;
                Vec2 p1 = wb.viewport().worldToScreen(n->position);
                Vec2 p2 = wb.viewport().worldToScreen(n->position + n->size);
                bool sel = (n->id == st.selectedId);
                HPEN pen = CreatePen(PS_DASH, sel ? 2 : 1, sel ? RGB(37, 99, 235) : RGB(148, 163, 184));
                HBRUSH br = CreateSolidBrush(RGB(226, 232, 240));
                HGDIOBJ op = SelectObject(memDC, pen);
                HGDIOBJ ob = SelectObject(memDC, br);
                RoundRect(memDC, static_cast<int>(p1.x), static_cast<int>(p1.y),
                          static_cast<int>(p2.x), static_cast<int>(p2.y), 12, 12);
                SelectObject(memDC, ob); DeleteObject(br);
                SelectObject(memDC, op); DeleteObject(pen);
                SetTextColor(memDC, RGB(51, 65, 85));
                std::wstring title = utf8ToWide(n->title);
                TextOutW(memDC, static_cast<int>(p1.x) + 10, static_cast<int>(p1.y) + 6,
                         title.c_str(), static_cast<int>(title.size()));
            }

            // 2) Edges
            for (const Edge* e : doc.allEdges()) {
                const Node* s = doc.findNode(e->source);
                const Node* t = doc.findNode(e->target);
                if (!s || !t) continue;
                Vec2 sc = wb.viewport().worldToScreen(s->bounds().center());
                Vec2 tc = wb.viewport().worldToScreen(t->bounds().center());
                bool hi = isEdgeInHighlightedPath(st, e->source, e->target);
                COLORREF ec = hi ? RGB(234, 88, 12) : RGB(100, 116, 139);
                drawArrow(memDC, static_cast<int>(sc.x), static_cast<int>(sc.y),
                          static_cast<int>(tc.x), static_cast<int>(tc.y), ec, hi);
                std::wstring rel = utf8ToWide(e->relation);
                SetTextColor(memDC, hi ? RGB(194, 65, 12) : RGB(71, 85, 105));
                TextOutW(memDC, static_cast<int>((sc.x + tc.x) * 0.5) - 12,
                         static_cast<int>((sc.y + tc.y) * 0.5) - 16,
                         rel.c_str(), static_cast<int>(rel.size()));
            }

            // 3) Non-group nodes
            for (const Node* n : nodes) {
                if (n->kind == NodeKind::Group) continue;
                Vec2 p1 = wb.viewport().worldToScreen(n->position);
                Vec2 p2 = wb.viewport().worldToScreen(n->position + n->size);
                bool sel = (n->id == st.selectedId);
                COLORREF fill = parseHexColor(n->color, RGB(79, 70, 229));
                COLORREF textColor = (n->kind == NodeKind::Note) ? RGB(30, 41, 59) : RGB(255, 255, 255);
                COLORREF border = sel ? RGB(249, 115, 22) : (n->pinned ? RGB(16, 185, 129) : RGB(30, 41, 59));

                HPEN pen = CreatePen(PS_SOLID, sel ? 3 : 1, border);
                HBRUSH br = CreateSolidBrush(fill);
                HGDIOBJ op = SelectObject(memDC, pen);
                HGDIOBJ ob = SelectObject(memDC, br);
                RoundRect(memDC, static_cast<int>(p1.x), static_cast<int>(p1.y),
                          static_cast<int>(p2.x), static_cast<int>(p2.y), 10, 10);
                SelectObject(memDC, ob); DeleteObject(br);
                SelectObject(memDC, op); DeleteObject(pen);

                SetTextColor(memDC, textColor);
                RECT tr{static_cast<int>(p1.x) + 10, static_cast<int>(p1.y) + 8,
                        static_cast<int>(p2.x) - 10, static_cast<int>(p2.y) - 8};
                std::wstring title = utf8ToWide(n->title);
                if (n->pinned) title = L"📌 " + title;
                SelectObject(memDC, st.titleFont);
                DrawTextW(memDC, title.c_str(), static_cast<int>(title.size()), &tr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
                SelectObject(memDC, st.uiFont);
                tr.top += 20;
                std::string body = !n->url.empty() ? n->url : (!n->content.empty() ? n->content : n->entityType);
                if (!body.empty()) {
                    std::wstring wbText = utf8ToWide(body);
                    DrawTextW(memDC, wbText.c_str(), static_cast<int>(wbText.size()), &tr, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
                }
            }

            // Hint watermark in bottom-left
            SetTextColor(memDC, RGB(148, 163, 184));
            std::wstring hint = L"提示: 拖拽节点移动 | 拖拽空白处平移 | 滚轮缩放 | 双击空白快速插入笔记";
            TextOutW(memDC, 12, h - 22, hint.c_str(), static_cast<int>(hint.size()));

            SelectObject(memDC, oldFont);
            BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
            SelectObject(memDC, oldBmp);
            DeleteObject(bmp);
            DeleteDC(memDC);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            SetFocus(hwnd);
            SetCapture(hwnd);
            int mx = GET_X_LPARAM(lp);
            int my = GET_Y_LPARAM(lp);
            st.lastMouse = {mx, my};
            Vec2 world = wb.viewport().screenToWorld({static_cast<double>(mx), static_cast<double>(my)});
            EntityId hit = wb.hitTest(world);
            if (hit != kInvalidId) {
                st.selectedId = hit;
                st.dragNodeId = hit;
                st.draggingNode = true;
                wb.select(hit, false);
                st.refreshInspector();
                st.refreshOutlineAndAnalytics();
            } else {
                st.panningView = true;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEMOVE: {
            int mx = GET_X_LPARAM(lp);
            int my = GET_Y_LPARAM(lp);
            int dx = mx - st.lastMouse.x;
            int dy = my - st.lastMouse.y;
            st.lastMouse = {mx, my};
            if (st.draggingNode && st.dragNodeId != kInvalidId) {
                double z = wb.viewport().zoom;
                wb.moveBy({st.dragNodeId}, {static_cast<double>(dx) / z, static_cast<double>(dy) / z});
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (st.panningView) {
                wb.panBy({static_cast<double>(dx), static_cast<double>(dy)});
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            ReleaseCapture();
            st.draggingNode = false;
            st.panningView = false;
            st.dragNodeId = kInvalidId;
            return 0;
        }
        case WM_LBUTTONDBLCLK: {
            int mx = GET_X_LPARAM(lp);
            int my = GET_Y_LPARAM(lp);
            Vec2 world = wb.viewport().screenToWorld({static_cast<double>(mx), static_cast<double>(my)});
            ToolRequest req;
            req.title = "新笔记";
            req.content = "双击创建，在右侧面板编辑";
            req.position = world;
            auto res = st.app->useTool("insert_note", req);
            if (res) {
                st.selectedId = res.value();
                st.appendLog("[TOOL] 双击插入笔记 id=" + std::to_string(res.value()));
                st.refreshAll();
            }
            return 0;
        }
        case WM_MOUSEWHEEL: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd, &pt);
            short delta = GET_WHEEL_DELTA_WPARAM(wp);
            double factor = (delta > 0) ? 1.12 : 0.89;
            wb.zoomAt({static_cast<double>(pt.x), static_cast<double>(pt.y)}, factor);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (!gState || !gState->app) return DefWindowProcW(hwnd, msg, wp, lp);
    auto& st = *gState;

    switch (msg) {
        case WM_SIZE:
            st.layoutChildren();
            return 0;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{};
            GetClientRect(hwnd, &rc);

            // Toolbar background
            RECT tb{0, 0, rc.right, GuiState::kToolbarH};
            HBRUSH tbBr = CreateSolidBrush(RGB(241, 245, 249));
            FillRect(hdc, &tb, tbBr);
            DeleteObject(tbBr);

            // Splitter bars
            HBRUSH spBr = CreateSolidBrush(RGB(203, 213, 225));
            if (st.paneCount >= 3) FillRect(hdc, &st.splitRect1, spBr);
            FillRect(hdc, &st.splitRect2, spBr);
            if (st.paneCount >= 4) FillRect(hdc, &st.splitRect3, spBr);
            DeleteObject(spBr);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_SETCURSOR: {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            if (st.activeSplitter != 0 ||
                (st.paneCount >= 3 && ptInRect(st.splitRect1, pt.x, pt.y)) ||
                ptInRect(st.splitRect2, pt.x, pt.y) ||
                (st.paneCount >= 4 && ptInRect(st.splitRect3, pt.x, pt.y))) {
                SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32644))); // IDC_SIZEWE
                return TRUE;
            }
            break;
        }

        case WM_LBUTTONDOWN: {
            int mx = GET_X_LPARAM(lp);
            int my = GET_Y_LPARAM(lp);
            if (st.paneCount >= 3 && ptInRect(st.splitRect1, mx, my)) st.activeSplitter = 1;
            else if (ptInRect(st.splitRect2, mx, my)) st.activeSplitter = 2;
            else if (st.paneCount >= 4 && ptInRect(st.splitRect3, mx, my)) st.activeSplitter = 3;
            if (st.activeSplitter != 0) {
                SetCapture(hwnd);
                return 0;
            }
            break;
        }

        case WM_MOUSEMOVE: {
            if (st.activeSplitter != 0) {
                RECT rc{};
                GetClientRect(hwnd, &rc);
                const int mx = GET_X_LPARAM(lp);
                const int totalW = static_cast<int>(rc.right);
                const int halfW = totalW / 2;
                if (st.activeSplitter == 1) {
                    st.leftPaneW = std::max(GuiState::kMinPaneW, std::min(mx, halfW));
                } else if (st.activeSplitter == 2) {
                    const int rightTotal = totalW - mx;
                    const int fW = (st.paneCount >= 4) ? st.farRightPaneW + GuiState::kSplitterW : 0;
                    st.rightPaneW = std::max(GuiState::kMinPaneW, std::min(rightTotal - fW, halfW));
                } else if (st.activeSplitter == 3) {
                    st.farRightPaneW = std::max(GuiState::kMinPaneW, std::min(totalW - mx, halfW));
                }
                st.layoutChildren();
                return 0;
            }
            break;
        }

        case WM_LBUTTONUP:
            if (st.activeSplitter != 0) {
                ReleaseCapture();
                st.activeSplitter = 0;
                return 0;
            }
            break;

        case WM_COMMAND: {
            const int id = LOWORD(wp);
            const int notif = HIWORD(wp);

            if (id == ID_LIST_NODES && notif == LBN_SELCHANGE) {
                int idx = static_cast<int>(SendMessageW(st.listNodes, LB_GETCURSEL, 0, 0));
                if (idx >= 0 && idx < static_cast<int>(st.listNodeIds.size())) {
                    st.selectedId = st.listNodeIds[idx];
                    st.app->whiteboard().select(st.selectedId, false);
                    st.refreshInspector();
                    InvalidateRect(st.canvasWnd, nullptr, FALSE);
                }
                return 0;
            }

            switch (id) {
                case ID_BTN_PANE_2: st.paneCount = 2; st.layoutChildren(); st.refreshAll(); st.appendLog("[VIEW] 切换为 2 栏布局"); break;
                case ID_BTN_PANE_3: st.paneCount = 3; st.layoutChildren(); st.refreshAll(); st.appendLog("[VIEW] 切换为 3 栏布局"); break;
                case ID_BTN_PANE_4: st.paneCount = 4; st.layoutChildren(); st.refreshAll(); st.appendLog("[VIEW] 切换为 4 栏布局"); break;

                case ID_BTN_NEW:
                    st.app->newDocument("未命名白板");
                    st.selectedId = kInvalidId;
                    st.highlightedPath.clear();
                    st.appendLog("[FILE] 已新建文档");
                    st.refreshAll();
                    break;

                case ID_BTN_OPEN: {
                    auto path = st.pickOpenFile(L"GraphBoard JSON (*.json)\0*.json\0All Files (*.*)\0*.*\0");
                    if (!path.empty()) {
                        auto r = st.app->openDocument(path);
                        st.appendLog(r ? ("[OPEN] 已打开: " + path) : ("[ERR] " + r.error()));
                        st.selectedId = kInvalidId;
                        st.refreshAll();
                    }
                    break;
                }
                case ID_BTN_SAVE: {
                    auto path = st.app->document().filePath();
                    if (path.empty()) {
                        path = st.pickSaveFile(L"GraphBoard JSON (*.json)\0*.json\0", L"json");
                    }
                    if (!path.empty()) {
                        auto r = st.app->saveDocument(path);
                        st.appendLog(r ? ("[SAVE] 原子保存成功: " + path) : ("[ERR] " + r.error()));
                        st.refreshAll();
                    }
                    break;
                }
                case ID_BTN_CLOSE_DOC: {
                    auto r = st.app->closeDocument(false);
                    if (!r) {
                        int ans = MessageBoxW(hwnd, L"文档有未保存修改，确定放弃修改并关闭吗？", L"关闭确认", MB_YESNO | MB_ICONWARNING);
                        if (ans == IDYES) {
                            st.app->closeDocument(true);
                            st.appendLog("[CLOSE] 已放弃未保存修改并关闭文档");
                        }
                    } else {
                        st.appendLog("[CLOSE] 文档已关闭");
                    }
                    st.selectedId = kInvalidId;
                    st.highlightedPath.clear();
                    st.refreshAll();
                    break;
                }
                case ID_BTN_IMPORT_JSON: {
                    auto path = st.pickOpenFile(L"JSON Files (*.json)\0*.json\0");
                    if (!path.empty()) {
                        auto r = st.app->importFile(path, ImportFormat::Json);
                        st.appendLog(r ? ("[IMPORT] 导入 JSON 元素: " + std::to_string(r.value())) : ("[ERR] " + r.error()));
                        st.refreshAll();
                    }
                    break;
                }
                case ID_BTN_IMPORT_CSV: {
                    auto path = st.pickOpenFile(L"CSV Edges (*.csv)\0*.csv\0");
                    if (!path.empty()) {
                        auto r = st.app->importFile(path, ImportFormat::CsvEdges);
                        st.appendLog(r ? ("[IMPORT] 导入 CSV 关系元素: " + std::to_string(r.value())) : ("[ERR] " + r.error()));
                        st.refreshAll();
                    }
                    break;
                }
                case ID_BTN_EXPORT_SVG: {
                    auto path = st.pickSaveFile(L"SVG Vector (*.svg)\0*.svg\0", L"svg");
                    if (!path.empty()) {
                        auto r = st.app->exportFile(path, ExportFormat::Svg);
                        st.appendLog(r ? ("[EXPORT] SVG: " + path) : ("[ERR] " + r.error()));
                    }
                    break;
                }
                case ID_BTN_EXPORT_DOT: {
                    auto path = st.pickSaveFile(L"Graphviz DOT (*.dot)\0*.dot\0", L"dot");
                    if (!path.empty()) {
                        auto r = st.app->exportFile(path, ExportFormat::Dot);
                        st.appendLog(r ? ("[EXPORT] DOT: " + path) : ("[ERR] " + r.error()));
                    }
                    break;
                }
                case ID_BTN_EXPORT_MD: {
                    auto path = st.pickSaveFile(L"Markdown (*.md)\0*.md\0", L"md");
                    if (!path.empty()) {
                        auto r = st.app->exportFile(path, ExportFormat::Markdown);
                        st.appendLog(r ? ("[EXPORT] MD: " + path) : ("[ERR] " + r.error()));
                    }
                    break;
                }
                case ID_BTN_UNDO:
                    st.appendLog(st.app->history().undo(st.app->document()) ? "[EDIT] 已撤销" : "[EDIT] 无可撤销操作");
                    st.refreshAll();
                    break;
                case ID_BTN_REDO:
                    st.appendLog(st.app->history().redo(st.app->document()) ? "[EDIT] 已重做" : "[EDIT] 无可重做操作");
                    st.refreshAll();
                    break;
                case ID_BTN_LAYOUT_RUN: {
                    ToolRequest req; req.iterations = 100;
                    st.app->useTool("force_layout", req);
                    st.appendLog("[LAYOUT] 力导向布局仿真完成 (Fruchterman-Reingold)");
                    st.refreshAll();
                    break;
                }
                case ID_BTN_ADD_TEXT: {
                    ToolRequest req; req.title = "文本节点"; req.content = "双击或右侧编辑";
                    req.position = {80.0 + (st.app->document().nodeCount() % 5) * 40.0, 80.0 + (st.app->document().nodeCount() % 4) * 35.0};
                    auto r = st.app->useTool("insert_text", req);
                    if (r) { st.selectedId = r.value(); st.appendLog("[TOOL] 插入文本 id=" + std::to_string(r.value())); }
                    st.refreshAll();
                    break;
                }
                case ID_BTN_ADD_NOTE: {
                    ToolRequest req; req.title = "新笔记"; req.content = "记录灵感与摘录"; req.tags = {"note"};
                    req.position = {140.0 + (st.app->document().nodeCount() % 5) * 40.0, 140.0};
                    auto r = st.app->useTool("insert_note", req);
                    if (r) { st.selectedId = r.value(); st.appendLog("[TOOL] 插入笔记 id=" + std::to_string(r.value())); }
                    st.refreshAll();
                    break;
                }
                case ID_BTN_ADD_LINK: {
                    ToolRequest req; req.title = "参考链接"; req.url = "https://github.com"; req.content = "点击右侧修改 URL";
                    req.position = {200.0 + (st.app->document().nodeCount() % 5) * 40.0, 180.0};
                    auto r = st.app->useTool("insert_link", req);
                    if (r) { st.selectedId = r.value(); st.appendLog("[TOOL] 插入链接 id=" + std::to_string(r.value())); }
                    st.refreshAll();
                    break;
                }
                case ID_BTN_ADD_GROUP: {
                    ToolRequest req; req.title = "新分组";
                    if (st.selectedId != kInvalidId) req.targetIds.push_back(st.selectedId);
                    req.position = {100.0, 100.0};
                    auto r = st.app->useTool("insert_group", req);
                    if (r) { st.selectedId = r.value(); st.appendLog("[TOOL] 插入分组 id=" + std::to_string(r.value())); }
                    st.refreshAll();
                    break;
                }
                case ID_BTN_ADD_ENTITY: {
                    ToolRequest req; req.title = "新实体"; req.entityType = "Concept"; req.content = "关系图谱实体节点";
                    req.position = {240.0 + (st.app->document().nodeCount() % 5) * 35.0, 120.0};
                    auto r = st.app->useTool("insert_entity", req);
                    if (r) { st.selectedId = r.value(); st.appendLog("[TOOL] 插入实体 id=" + std::to_string(r.value())); }
                    st.refreshAll();
                    break;
                }
                case ID_BTN_ADD_EDGE: {
                    int i1 = static_cast<int>(SendMessageW(st.comboFrom, CB_GETCURSEL, 0, 0));
                    int i2 = static_cast<int>(SendMessageW(st.comboTo, CB_GETCURSEL, 0, 0));
                    if (i1 >= 0 && i2 >= 0 && i1 < static_cast<int>(st.comboIds.size()) &&
                        i2 < static_cast<int>(st.comboIds.size()) && i1 != i2) {
                        ToolRequest req;
                        req.sourceId = st.comboIds[i1];
                        req.targetId = st.comboIds[i2];
                        req.relation = "关联";
                        auto r = st.app->useTool("connect_edge", req);
                        st.appendLog(r ? "[TOOL] 已连接关系边" : ("[ERR] " + r.error()));
                        st.refreshAll();
                    } else {
                        st.appendLog("[TIP] 请在第4栏选择不同的起点和终点节点再连接边");
                    }
                    break;
                }
                case ID_BTN_DEMO_LOAD:
                    st.populateDemo();
                    break;

                case ID_BTN_APPLY_EDIT: {
                    if (st.selectedId == kInvalidId) break;
                    Node* n = st.app->document().findNode(st.selectedId);
                    if (!n) break;
                    Node updated = *n;
                    updated.title = getWindowTextUtf8(st.editTitle);
                    updated.content = getWindowTextUtf8(st.editContent);
                    updated.url = getWindowTextUtf8(st.editUrl);
                    updated.entityType = getWindowTextUtf8(st.editType);
                    updated.tags = splitTags(getWindowTextUtf8(st.editTags));
                    st.app->history().executeAndPush(std::make_unique<EditNodeCommand>(st.selectedId, std::move(updated)), st.app->document());
                    st.appendLog("[EDIT] 已更新节点属性 (可撤销)");
                    st.refreshAll();
                    break;
                }
                case ID_BTN_TOGGLE_PIN: {
                    if (st.selectedId == kInvalidId) break;
                    if (Node* n = st.app->document().findNode(st.selectedId)) {
                        st.app->whiteboard().setPinned(st.selectedId, !n->pinned);
                        st.appendLog(n->pinned ? "[VIEW] 已固定节点（布局时不动）" : "[VIEW] 已取消固定");
                        st.refreshAll();
                    }
                    break;
                }
                case ID_BTN_DELETE_NODE: {
                    if (st.selectedId == kInvalidId) break;
                    st.app->history().executeAndPush(std::make_unique<RemoveNodeCommand>(st.selectedId), st.app->document());
                    st.appendLog("[EDIT] 已删除节点 id=" + std::to_string(st.selectedId));
                    st.selectedId = kInvalidId;
                    st.highlightedPath.clear();
                    st.refreshAll();
                    break;
                }
                case ID_BTN_CALC_PATH: {
                    int i1 = static_cast<int>(SendMessageW(st.comboFrom, CB_GETCURSEL, 0, 0));
                    int i2 = static_cast<int>(SendMessageW(st.comboTo, CB_GETCURSEL, 0, 0));
                    if (i1 >= 0 && i2 >= 0 && i1 < static_cast<int>(st.comboIds.size()) &&
                        i2 < static_cast<int>(st.comboIds.size())) {
                        st.highlightedPath = st.app->knowledgeGraph().shortestPath(st.comboIds[i1], st.comboIds[i2]);
                        st.appendLog(st.highlightedPath.empty() ? "[KG] 两节点间无可达路径" :
                                     ("[KG] 找到最短路径，跳数: " + std::to_string(st.highlightedPath.size() - 1)));
                        st.refreshAll();
                    }
                    break;
                }
            }
            return 0;
        }

        case WM_CLOSE:
            st.app->gracefulShutdown();
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HWND makeCtrl(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int id, HFONT font) {
    HWND h = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
                             0, 0, 10, 10, parent,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                             GetModuleHandleW(nullptr), nullptr);
    if (h && font) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return h;
}

} // namespace

int runWin32Gui(Application& app) {
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    GuiState st;
    st.app = &app;
    gState = &st;
    ScopeExit clearState([&]() { gState = nullptr; });

    st.uiFont = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    st.titleFont = CreateFontW(16, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    ScopeExit freeFonts([&]() {
        if (st.uiFont) DeleteObject(st.uiFont);
        if (st.titleFont) DeleteObject(st.titleFont);
    });

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // IDC_ARROW
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"GraphBoardMainWindow";
    RegisterClassExW(&wc);

    WNDCLASSEXW cwc{};
    cwc.cbSize = sizeof(cwc);
    cwc.style = CS_DBLCLKS;
    cwc.lpfnWndProc = CanvasWndProc;
    cwc.hInstance = hInst;
    cwc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    cwc.lpszClassName = L"GraphBoardCanvas";
    RegisterClassExW(&cwc);

    st.mainWnd = CreateWindowExW(0, L"GraphBoardMainWindow", L"GraphBoard C++17",
                                 WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 1360, 820,
                                 nullptr, nullptr, hInst, nullptr);
    if (!st.mainWnd) return 1;

    // Toolbar buttons
    const std::pair<const wchar_t*, int> tbDefs[] = {
        {L"新建", ID_BTN_NEW}, {L"打开", ID_BTN_OPEN}, {L"保存", ID_BTN_SAVE}, {L"关闭", ID_BTN_CLOSE_DOC},
        {L"导入JSON", ID_BTN_IMPORT_JSON}, {L"导入CSV", ID_BTN_IMPORT_CSV},
        {L"导出SVG", ID_BTN_EXPORT_SVG}, {L"导出DOT", ID_BTN_EXPORT_DOT}, {L"导出MD", ID_BTN_EXPORT_MD},
        {L"撤销", ID_BTN_UNDO}, {L"重做", ID_BTN_REDO}, {L"力导向布局", ID_BTN_LAYOUT_RUN},
        {L"2栏", ID_BTN_PANE_2}, {L"3栏", ID_BTN_PANE_3}, {L"4栏", ID_BTN_PANE_4}
    };
    for (const auto& [label, id] : tbDefs) {
        st.toolbarBtns.push_back(makeCtrl(st.mainWnd, L"BUTTON", label, BS_PUSHBUTTON, id, st.uiFont));
    }

    // Pane 1: Tools & Outline
    st.lblTools     = makeCtrl(st.mainWnd, L"STATIC", L"工具模块", 0, 0, st.titleFont);
    st.btnAddText   = makeCtrl(st.mainWnd, L"BUTTON", L"+ 插入文本", BS_PUSHBUTTON, ID_BTN_ADD_TEXT, st.uiFont);
    st.btnAddNote   = makeCtrl(st.mainWnd, L"BUTTON", L"+ 插入笔记", BS_PUSHBUTTON, ID_BTN_ADD_NOTE, st.uiFont);
    st.btnAddLink   = makeCtrl(st.mainWnd, L"BUTTON", L"+ 插入链接", BS_PUSHBUTTON, ID_BTN_ADD_LINK, st.uiFont);
    st.btnAddGroup  = makeCtrl(st.mainWnd, L"BUTTON", L"+ 插入分组", BS_PUSHBUTTON, ID_BTN_ADD_GROUP, st.uiFont);
    st.btnAddEntity = makeCtrl(st.mainWnd, L"BUTTON", L"+ 插入实体", BS_PUSHBUTTON, ID_BTN_ADD_ENTITY, st.uiFont);
    st.btnAddEdge   = makeCtrl(st.mainWnd, L"BUTTON", L"+ 连接关系边", BS_PUSHBUTTON, ID_BTN_ADD_EDGE, st.uiFont);
    st.btnDemoLoad  = makeCtrl(st.mainWnd, L"BUTTON", L"重新加载演示", BS_PUSHBUTTON, ID_BTN_DEMO_LOAD, st.uiFont);
    st.lblOutline   = makeCtrl(st.mainWnd, L"STATIC", L"节点大纲", 0, 0, st.titleFont);
    st.listNodes    = makeCtrl(st.mainWnd, L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | LBS_NOTIFY, ID_LIST_NODES, st.uiFont);

    // Pane 2: Interactive Whiteboard Canvas
    st.canvasWnd = CreateWindowExW(WS_EX_CLIENTEDGE, L"GraphBoardCanvas", L"",
                                   WS_CHILD | WS_VISIBLE,
                                   0, 0, 400, 400, st.mainWnd,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_CANVAS)),
                                   hInst, nullptr);

    // Pane 3: Inspector
    st.lblInspector  = makeCtrl(st.mainWnd, L"STATIC", L"属性编辑 (可撤销)", 0, 0, st.titleFont);
    st.lblTitle      = makeCtrl(st.mainWnd, L"STATIC", L"标题", 0, 0, st.uiFont);
    st.editTitle     = makeCtrl(st.mainWnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, ID_EDIT_TITLE, st.uiFont);
    st.lblContent    = makeCtrl(st.mainWnd, L"STATIC", L"内容 / 笔记正文", 0, 0, st.uiFont);
    st.editContent   = makeCtrl(st.mainWnd, L"EDIT", L"", WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL, ID_EDIT_CONTENT, st.uiFont);
    st.lblUrl        = makeCtrl(st.mainWnd, L"STATIC", L"链接 URL", 0, 0, st.uiFont);
    st.editUrl       = makeCtrl(st.mainWnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, ID_EDIT_URL, st.uiFont);
    st.lblType       = makeCtrl(st.mainWnd, L"STATIC", L"图谱实体类型", 0, 0, st.uiFont);
    st.editType      = makeCtrl(st.mainWnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, ID_EDIT_TYPE, st.uiFont);
    st.lblTags       = makeCtrl(st.mainWnd, L"STATIC", L"标签 (逗号分隔)", 0, 0, st.uiFont);
    st.editTags      = makeCtrl(st.mainWnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, ID_EDIT_TAGS, st.uiFont);
    st.btnApplyEdit  = makeCtrl(st.mainWnd, L"BUTTON", L"应用修改", BS_PUSHBUTTON, ID_BTN_APPLY_EDIT, st.uiFont);
    st.btnTogglePin  = makeCtrl(st.mainWnd, L"BUTTON", L"固定节点 (Pin)", BS_PUSHBUTTON, ID_BTN_TOGGLE_PIN, st.uiFont);
    st.btnDeleteNode = makeCtrl(st.mainWnd, L"BUTTON", L"删除选中节点", BS_PUSHBUTTON, ID_BTN_DELETE_NODE, st.uiFont);

    // Pane 4: Analytics & Log
    st.lblAnalytics  = makeCtrl(st.mainWnd, L"STATIC", L"关系图谱分析", 0, 0, st.titleFont);
    st.editAnalytics = makeCtrl(st.mainWnd, L"EDIT", L"", WS_BORDER | ES_MULTILINE | ES_READONLY | WS_VSCROLL, ID_EDIT_ANALYTICS, st.uiFont);
    st.lblPath       = makeCtrl(st.mainWnd, L"STATIC", L"最短路径 / 连边起止节点", 0, 0, st.uiFont);
    st.comboFrom     = makeCtrl(st.mainWnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, ID_COMBO_PATH_FROM, st.uiFont);
    st.comboTo       = makeCtrl(st.mainWnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, ID_COMBO_PATH_TO, st.uiFont);
    st.btnCalcPath   = makeCtrl(st.mainWnd, L"BUTTON", L"计算最短路径并高亮", BS_PUSHBUTTON, ID_BTN_CALC_PATH, st.uiFont);
    st.lblLog        = makeCtrl(st.mainWnd, L"STATIC", L"系统日志 (RAII)", 0, 0, st.titleFont);
    st.editLog       = makeCtrl(st.mainWnd, L"EDIT", L"", WS_BORDER | ES_MULTILINE | ES_READONLY | WS_VSCROLL, ID_EDIT_LOG, st.uiFont);

    st.appendLog("[RAII] 子系统就绪：文件原子写入 / 撤销事务 / 自动保存线程 / 优雅停机");
    st.populateDemo();
    st.layoutChildren();

    ShowWindow(st.mainWnd, SW_SHOW);
    UpdateWindow(st.mainWnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

} // namespace graphboard

#endif // _WIN32
