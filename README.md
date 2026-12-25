# GraphBoard（C++17）

GraphBoard 是一个遵循 **RAII** 资源管理标准与 **Graceful Shutdown（优雅停机）** 机制的模块化关系图谱与白板编辑引擎，零第三方依赖，支持标准 `Makefile` 与 `CMake` 构建。

## 技术选型

选择 **C++17** 的原因在于其原生、确定性的 **RAII**（Resource Acquisition Is Initialization）析构语义，无需垃圾回收器即可严格保证文件句柄、临时原子写入文件、线程生命周期、POSIX 信号处理器以及编辑事务在正常返回或异常栈展开时确定性释放与回滚。

## 目录结构

```text
graphboard/
├── CMakeLists.txt
├── Makefile
├── README.md
├── include/graphboard/
│   ├── core/
│   │   ├── Types.hpp          # 节点/边/几何模型与 Result<T> 错误返回类型
│   │   ├── Raii.hpp           # ScopeExit / FileHandle / AtomicFileWriter / WorkerThread / SignalGuard
│   │   ├── Json.hpp           # 零依赖 RFC 8259 JSON 解析与序列化
│   │   └── Logger.hpp         # 线程安全日志器
│   ├── document/
│   │   ├── Document.hpp       # 文档 CRUD、脏标记、文本/笔记/链接/分组/实体插入辅助
│   │   ├── Command.hpp        # 命令模式、UndoRedoStack、RAII ScopedTransaction
│   │   └── Persistence.hpp    # 打开/保存/关闭、导入(JSON/CSV)、导出(JSON/SVG/DOT/Markdown)
│   ├── graph/
│   │   ├── KnowledgeGraph.hpp # 关系图谱查询：邻居、类型/标签检索、BFS 最短路径、k-跳子图、度统计
│   │   └── ForceLayout.hpp    # 力导向图布局（Fruchterman-Reingold + 冷却 + 节点固定 + 分组自适应）
│   ├── whiteboard/
│   │   └── Whiteboard.hpp     # 白板视口平移缩放、命中测试、选中、Z-order、分组联动移动
│   ├── tools/
│   │   └── ToolModules.hpp    # 可扩展工具注册表与 8 个内置工具模块
│   └── app/
│       └── Application.hpp    # 顶层应用生命周期、后台自动保存与优雅停机协调
├── src/                       # 对应实现与 main.cpp CLI / Demo
└── tests/
    └── test_graphboard.cpp    # 覆盖全部模块的单元测试
```

## 核心工具模块

| 工具 ID | 功能 |
| :--- | :--- |
| `select` | 选择、命中测试与拖拽移动（支持分组联动） |
| `insert_text` | 插入文本节点 |
| `insert_note` | 插入笔记节点（标题、正文、标签） |
| `insert_link` | 插入链接节点（标题、URL、描述；校验非空 URL） |
| `insert_group` | 插入分组容器并自动包络子节点边界 |
| `insert_entity` | 插入关系图谱实体节点（带类型标签） |
| `connect_edge` | 连接关系边（带关系语义标签与权重） |
| `force_layout` | 执行力导向布局仿真 |

## RAII 与优雅停机设计

- **`FileHandle`**：封装 `FILE*`，析构自动 `fclose`。
- **`AtomicFileWriter`**：先写入同目录临时文件，`commit()` 时刷新并原子 `rename`；若未提交即析构，自动关闭并删除临时文件，杜绝半写损坏。
- **`ScopedTransaction`**：编辑事务在离开作用域时若未显式 `commit()`，自动反向撤销（rollback）所有已执行子命令。
- **`WorkerThread`**：C++17 下的 `jthread` 等价封装，析构自动请求停止并 `join()`。
- **`SignalGuard`**：安装 `SIGINT` / `SIGTERM` 处理器并在析构时恢复旧处理器。
- **`Application::gracefulShutdown()`**：置位停机标志 → 唤醒并 join 后台自动保存线程 → 若文档有未保存修改，原子写入恢复快照 `.graphboard_recovery.json` → 幂等结束。

## 构建与运行

### 方式一：Makefile
```bash
make          # 编译主程序与单元测试
make test     # 运行全部单元测试
make demo     # 运行内置演示并生成 demo_graphboard.{json,svg,dot,md}
./build/graphboard   # 启动交互式 CLI（输入 help 查看命令，quit 触发优雅停机）
```

### 方式二：CMake
```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```
