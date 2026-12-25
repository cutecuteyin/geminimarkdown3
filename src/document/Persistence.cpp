#include "graphboard/document/Persistence.hpp"

#include <cmath>
#include <fstream>
#include <sstream>
#include <unordered_map>

#include "graphboard/core/Json.hpp"
#include "graphboard/core/Raii.hpp"

namespace graphboard {

namespace {

std::string xmlEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '&':  out += "&amp;"; break;
            case '<':  out += "&lt;"; break;
            case '>':  out += "&gt;"; break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

std::string dotEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') out.push_back('\\');
        if (c == '\n') { out += "\\n"; continue; }
        out.push_back(c);
    }
    return out;
}

Result<std::string> readEntireFile(const std::string& path) {
    FileHandle fp(std::fopen(path.c_str(), "rb"));
    if (!fp) {
        return Result<std::string>::err("Failed to open file for reading: " + path);
    }
    std::string content;
    char buf[4096];
    while (std::size_t n = std::fread(buf, 1, sizeof(buf), fp.get())) {
        content.append(buf, n);
    }
    if (std::ferror(fp.get())) {
        return Result<std::string>::err("I/O error while reading: " + path);
    }
    return Result<std::string>::ok(std::move(content));
}

Result<void> writeFileAtomic(const std::string& path, const std::string& data) {
    AtomicFileWriter writer(path);
    if (!writer.isOpen()) {
        return Result<void>::err("Failed to open temp file for writing: " + path);
    }
    if (!writer.write(data)) {
        return Result<void>::err("Failed to write data to: " + path);
    }
    if (!writer.commit()) {
        return Result<void>::err("Failed to atomically commit file: " + path);
    }
    return Result<void>::ok();
}

std::string trim(const std::string& s) {
    std::size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    std::size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> cols;
    std::string cur;
    bool inQuotes = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '"') {
            if (inQuotes && i + 1 < line.size() && line[i + 1] == '"') {
                cur.push_back('"');
                ++i;
            } else {
                inQuotes = !inQuotes;
            }
        } else if (c == ',' && !inQuotes) {
            cols.push_back(trim(cur));
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    cols.push_back(trim(cur));
    return cols;
}

} // namespace

std::string Persistence::serializeJson(const Document& doc) {
    JsonValue::Object root;
    root["format"] = "graphboard-v1";
    root["title"] = doc.title();

    JsonValue::Array nodesArr;
    for (const Node* n : doc.allNodes()) {
        JsonValue::Object obj;
        obj["id"] = n->id;
        obj["kind"] = nodeKindToString(n->kind);
        obj["title"] = n->title;
        obj["content"] = n->content;
        obj["url"] = n->url;
        obj["entityType"] = n->entityType;
        obj["x"] = n->position.x;
        obj["y"] = n->position.y;
        obj["width"] = n->size.x;
        obj["height"] = n->size.y;
        obj["color"] = n->color;
        obj["zIndex"] = n->zIndex;
        obj["pinned"] = n->pinned;
        obj["locked"] = n->locked;
        obj["parentGroup"] = n->parentGroup;

        JsonValue::Array tagsArr;
        for (const auto& t : n->tags) tagsArr.emplace_back(t);
        obj["tags"] = std::move(tagsArr);

        JsonValue::Array childArr;
        for (EntityId cid : n->children) childArr.emplace_back(cid);
        obj["children"] = std::move(childArr);

        JsonValue::Object metaObj;
        for (const auto& [k, v] : n->metadata) metaObj[k] = v;
        obj["metadata"] = std::move(metaObj);

        nodesArr.emplace_back(std::move(obj));
    }
    root["nodes"] = std::move(nodesArr);

    JsonValue::Array edgesArr;
    for (const Edge* e : doc.allEdges()) {
        JsonValue::Object obj;
        obj["id"] = e->id;
        obj["source"] = e->source;
        obj["target"] = e->target;
        obj["relation"] = e->relation;
        obj["weight"] = e->weight;
        obj["directed"] = e->directed;
        obj["color"] = e->color;
        edgesArr.emplace_back(std::move(obj));
    }
    root["edges"] = std::move(edgesArr);

    return JsonValue(std::move(root)).dump(true);
}

Result<Document> Persistence::deserializeJson(const std::string& jsonText) {
    auto parsed = JsonValue::parse(jsonText);
    if (!parsed) {
        return Result<Document>::err("JSON parse error: " + parsed.error());
    }
    const JsonValue& root = parsed.value();
    if (!root.isObject()) {
        return Result<Document>::err("Document JSON root must be an object");
    }

    std::string title = "Untitled";
    if (const auto* t = root.get("title"); t && t->isString()) title = t->asString();
    Document doc(std::move(title));

    if (const auto* nodes = root.get("nodes"); nodes && nodes->isArray()) {
        for (const auto& jn : nodes->asArray()) {
            if (!jn.isObject()) continue;
            Node n;
            if (const auto* v = jn.get("id"))          n.id = static_cast<EntityId>(v->asInt());
            if (const auto* v = jn.get("kind"))        n.kind = nodeKindFromString(v->asString());
            if (const auto* v = jn.get("title"))       n.title = v->asString();
            if (const auto* v = jn.get("content"))     n.content = v->asString();
            if (const auto* v = jn.get("url"))         n.url = v->asString();
            if (const auto* v = jn.get("entityType"))  n.entityType = v->asString();
            if (const auto* v = jn.get("x"))           n.position.x = v->asNumber();
            if (const auto* v = jn.get("y"))           n.position.y = v->asNumber();
            if (const auto* v = jn.get("width"))       n.size.x = v->asNumber(180.0);
            if (const auto* v = jn.get("height"))      n.size.y = v->asNumber(80.0);
            if (const auto* v = jn.get("color"))       n.color = v->asString();
            if (const auto* v = jn.get("zIndex"))      n.zIndex = static_cast<int>(v->asInt());
            if (const auto* v = jn.get("pinned"))      n.pinned = v->asBool();
            if (const auto* v = jn.get("locked"))      n.locked = v->asBool();
            if (const auto* v = jn.get("parentGroup")) n.parentGroup = static_cast<EntityId>(v->asInt());
            if (const auto* v = jn.get("tags"); v && v->isArray()) {
                for (const auto& tag : v->asArray()) {
                    if (tag.isString()) n.tags.push_back(tag.asString());
                }
            }
            if (const auto* v = jn.get("children"); v && v->isArray()) {
                for (const auto& cid : v->asArray()) {
                    n.children.push_back(static_cast<EntityId>(cid.asInt()));
                }
            }
            if (const auto* v = jn.get("metadata"); v && v->isObject()) {
                for (const auto& [mk, mv] : v->asObject()) {
                    if (mv.isString()) n.metadata[mk] = mv.asString();
                }
            }
            doc.addNode(std::move(n));
        }
    }

    if (const auto* edges = root.get("edges"); edges && edges->isArray()) {
        for (const auto& je : edges->asArray()) {
            if (!je.isObject()) continue;
            Edge e;
            if (const auto* v = je.get("id"))       e.id = static_cast<EntityId>(v->asInt());
            if (const auto* v = je.get("source"))   e.source = static_cast<EntityId>(v->asInt());
            if (const auto* v = je.get("target"))   e.target = static_cast<EntityId>(v->asInt());
            if (const auto* v = je.get("relation")) e.relation = v->asString();
            if (const auto* v = je.get("weight"))   e.weight = v->asNumber(1.0);
            if (const auto* v = je.get("directed")) e.directed = v->asBool(true);
            if (const auto* v = je.get("color"))    e.color = v->asString();
            doc.addEdge(std::move(e));
        }
    }

    doc.clearDirty();
    return Result<Document>::ok(std::move(doc));
}

Result<Document> Persistence::open(const std::string& path) {
    auto data = readEntireFile(path);
    if (!data) return Result<Document>::err(data.error());
    auto doc = deserializeJson(data.value());
    if (!doc) return doc;
    doc.value().setFilePath(path);
    doc.value().clearDirty();
    doc.value().setClosed(false);
    return doc;
}

Result<void> Persistence::save(Document& doc, const std::string& path) {
    const std::string target = path.empty() ? doc.filePath() : path;
    if (target.empty()) {
        return Result<void>::err("No save path specified");
    }
    const std::string json = serializeJson(doc);
    auto res = writeFileAtomic(target, json);
    if (!res) return res;
    doc.setFilePath(target);
    doc.clearDirty();
    return Result<void>::ok();
}

Result<void> Persistence::close(Document& doc, bool forceDiscard) {
    if (doc.isDirty() && !forceDiscard) {
        return Result<void>::err("Document has unsaved changes; save first or pass forceDiscard=true");
    }
    doc.clear();
    doc.setFilePath("");
    doc.clearDirty();
    doc.setClosed(true);
    return Result<void>::ok();
}

Result<std::size_t> Persistence::importFromFile(Document& doc, const std::string& path,
                                                ImportFormat format) {
    auto raw = readEntireFile(path);
    if (!raw) return Result<std::size_t>::err(raw.error());

    std::size_t imported = 0;
    if (format == ImportFormat::Json) {
        auto other = deserializeJson(raw.value());
        if (!other) return Result<std::size_t>::err(other.error());
        std::unordered_map<EntityId, EntityId> idMap;
        for (const Node* n : other.value().allNodes()) {
            Node copy = *n;
            const EntityId oldId = copy.id;
            copy.id = kInvalidId;
            copy.children.clear();
            copy.parentGroup = kInvalidId;
            idMap[oldId] = doc.addNode(std::move(copy));
            ++imported;
        }
        // Remap group hierarchy
        for (const Node* n : other.value().allNodes()) {
            if (n->kind == NodeKind::Group) {
                EntityId newGroupId = idMap[n->id];
                for (EntityId oldChild : n->children) {
                    if (idMap.count(oldChild)) {
                        doc.addNodeToGroup(idMap[oldChild], newGroupId);
                    }
                }
            }
        }
        for (const Edge* e : other.value().allEdges()) {
            if (!idMap.count(e->source) || !idMap.count(e->target)) continue;
            Edge copy = *e;
            copy.id = kInvalidId;
            copy.source = idMap[e->source];
            copy.target = idMap[e->target];
            doc.addEdge(std::move(copy));
            ++imported;
        }
        return Result<std::size_t>::ok(imported);
    }

    // CSV format: source,relation,target[,weight]
    std::istringstream iss(raw.value());
    std::string line;
    std::unordered_map<std::string, EntityId> nameToId;
    for (const Node* n : doc.allNodes()) {
        nameToId[n->title] = n->id;
    }

    bool firstLine = true;
    int rowIdx = 0;
    while (std::getline(iss, line)) {
        line = trim(line);
        if (line.empty()) continue;
        auto cols = splitCsvLine(line);
        if (cols.size() < 3) continue;
        if (firstLine && (cols[0] == "source" || cols[0] == "Source")) {
            firstLine = false;
            continue;
        }
        firstLine = false;
        auto getOrCreate = [&](const std::string& name) -> EntityId {
            auto it = nameToId.find(name);
            if (it != nameToId.end()) return it->second;
            Vec2 pos{static_cast<double>((rowIdx % 5) * 210), static_cast<double>((rowIdx / 5) * 140)};
            ++rowIdx;
            EntityId id = doc.insertEntity(name, "Entity", pos);
            nameToId[name] = id;
            ++imported;
            return id;
        };
        Edge e;
        e.source = getOrCreate(cols[0]);
        e.relation = cols[1];
        e.target = getOrCreate(cols[2]);
        if (cols.size() >= 4 && !cols[3].empty()) {
            try { e.weight = std::stod(cols[3]); } catch (...) { e.weight = 1.0; }
        }
        doc.addEdge(std::move(e));
        ++imported;
    }
    return Result<std::size_t>::ok(imported);
}

std::string Persistence::exportSvg(const Document& doc) {
    const auto nodes = doc.allNodes();
    double minX = 0.0, minY = 0.0, maxX = 800.0, maxY = 600.0;
    if (!nodes.empty()) {
        minX = nodes.front()->position.x;
        minY = nodes.front()->position.y;
        maxX = minX + nodes.front()->size.x;
        maxY = minY + nodes.front()->size.y;
        for (const Node* n : nodes) {
            minX = std::min(minX, n->position.x);
            minY = std::min(minY, n->position.y);
            maxX = std::max(maxX, n->position.x + n->size.x);
            maxY = std::max(maxY, n->position.y + n->size.y);
        }
    }
    const double pad = 40.0;
    const double w = (maxX - minX) + pad * 2.0;
    const double h = (maxY - minY) + pad * 2.0;

    std::ostringstream out;
    out << "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\""
        << (minX - pad) << " " << (minY - pad) << " " << w << " " << h
        << "\" width=\"" << w << "\" height=\"" << h << "\">\n";
    out << "  <rect x=\"" << (minX - pad) << "\" y=\"" << (minY - pad)
        << "\" width=\"" << w << "\" height=\"" << h << "\" fill=\"#F8FAFC\"/>\n";
    out << "  <defs><marker id=\"arrow\" viewBox=\"0 0 10 10\" refX=\"10\" refY=\"5\" "
        << "markerWidth=\"6\" markerHeight=\"6\" orient=\"auto-start-reverse\">"
        << "<path d=\"M 0 0 L 10 5 L 0 10 z\" fill=\"#64748B\"/></marker></defs>\n";

    // Groups first
    for (const Node* n : nodes) {
        if (n->kind != NodeKind::Group) continue;
        out << "  <rect x=\"" << n->position.x << "\" y=\"" << n->position.y
            << "\" width=\"" << n->size.x << "\" height=\"" << n->size.y
            << "\" rx=\"10\" fill=\"" << xmlEscape(n->color) << "\" fill-opacity=\"0.35\""
            << " stroke=\"#94A3B8\" stroke-dasharray=\"6 4\"/>\n";
        out << "  <text x=\"" << (n->position.x + 12) << "\" y=\"" << (n->position.y + 18)
            << "\" font-family=\"sans-serif\" font-size=\"13\" font-weight=\"bold\" fill=\"#334155\">"
            << xmlEscape(n->title) << "</text>\n";
    }

    // Edges
    for (const Edge* e : doc.allEdges()) {
        const Node* s = doc.findNode(e->source);
        const Node* t = doc.findNode(e->target);
        if (!s || !t) continue;
        const Vec2 sc = s->bounds().center();
        const Vec2 tc = t->bounds().center();
        out << "  <line x1=\"" << sc.x << "\" y1=\"" << sc.y
            << "\" x2=\"" << tc.x << "\" y2=\"" << tc.y
            << "\" stroke=\"" << xmlEscape(e->color) << "\" stroke-width=\"1.8\"";
        if (e->directed) out << " marker-end=\"url(#arrow)\"";
        out << "/>\n";
        out << "  <text x=\"" << ((sc.x + tc.x) * 0.5) << "\" y=\"" << ((sc.y + tc.y) * 0.5 - 6)
            << "\" text-anchor=\"middle\" font-family=\"sans-serif\" font-size=\"11\" fill=\"#475569\">"
            << xmlEscape(e->relation) << "</text>\n";
    }

    // Non-group nodes
    for (const Node* n : nodes) {
        if (n->kind == NodeKind::Group) continue;
        const std::string textFill = (n->kind == NodeKind::Note) ? "#1E293B" : "#FFFFFF";
        out << "  <rect x=\"" << n->position.x << "\" y=\"" << n->position.y
            << "\" width=\"" << n->size.x << "\" height=\"" << n->size.y
            << "\" rx=\"8\" fill=\"" << xmlEscape(n->color) << "\"/>\n";
        out << "  <text x=\"" << (n->position.x + 12) << "\" y=\"" << (n->position.y + 26)
            << "\" font-family=\"sans-serif\" font-size=\"13\" font-weight=\"bold\" fill=\""
            << textFill << "\">" << xmlEscape(n->title) << "</text>\n";
        if (!n->content.empty()) {
            out << "  <text x=\"" << (n->position.x + 12) << "\" y=\"" << (n->position.y + 46)
                << "\" font-family=\"sans-serif\" font-size=\"11\" fill=\"" << textFill << "\">"
                << xmlEscape(n->content.substr(0, 36)) << "</text>\n";
        }
    }
    out << "</svg>\n";
    return out.str();
}

std::string Persistence::exportDot(const Document& doc) {
    std::ostringstream out;
    out << "digraph \"" << dotEscape(doc.title()) << "\" {\n";
    out << "  node [shape=box, style=rounded, fontname=\"sans-serif\"];\n";
    for (const Node* n : doc.allNodes()) {
        if (n->kind == NodeKind::Group) continue;
        out << "  n" << n->id << " [label=\"" << dotEscape(n->title)
            << " (" << nodeKindToString(n->kind) << ")\"];\n";
    }
    for (const Edge* e : doc.allEdges()) {
        out << "  n" << e->source << " -> n" << e->target
            << " [label=\"" << dotEscape(e->relation) << "\"];\n";
    }
    out << "}\n";
    return out.str();
}

std::string Persistence::exportMarkdown(const Document& doc) {
    std::ostringstream out;
    out << "# " << doc.title() << "\n\n";
    out << "## Nodes (" << doc.nodeCount() << ")\n\n";
    for (const Node* n : doc.allNodes()) {
        out << "- **[" << nodeKindToString(n->kind) << "] " << n->title << "** (id=" << n->id << ")";
        if (!n->entityType.empty()) out << " — type: `" << n->entityType << "`";
        if (!n->url.empty()) out << " — [" << n->url << "](" << n->url << ")";
        out << "\n";
        if (!n->content.empty()) out << "  > " << n->content << "\n";
    }
    out << "\n## Relations (" << doc.edgeCount() << ")\n\n";
    for (const Edge* e : doc.allEdges()) {
        const Node* s = doc.findNode(e->source);
        const Node* t = doc.findNode(e->target);
        out << "- " << (s ? s->title : std::to_string(e->source))
            << " —`" << e->relation << "`→ "
            << (t ? t->title : std::to_string(e->target))
            << " (weight=" << e->weight << ")\n";
    }
    return out.str();
}

Result<void> Persistence::exportToFile(const Document& doc, const std::string& path,
                                       ExportFormat format) {
    std::string payload;
    switch (format) {
        case ExportFormat::Json:     payload = serializeJson(doc); break;
        case ExportFormat::Svg:      payload = exportSvg(doc); break;
        case ExportFormat::Dot:      payload = exportDot(doc); break;
        case ExportFormat::Markdown: payload = exportMarkdown(doc); break;
    }
    return writeFileAtomic(path, payload);
}

} // namespace graphboard
