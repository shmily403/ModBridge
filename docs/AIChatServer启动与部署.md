# AIChatServer 启动与部署记录

> 本次迭代覆盖：在 `ChatServer` HTTP 服务层之上新增 `AIChatServer` 可执行入口，补充 gflags 命令行参数、`ChatServer.conf` 默认配置、环境变量读取、启动参数校验、信号退出和独立 CMake 构建流程，让服务可以作为独立进程启动和部署。

---

## 一、概览

| 维度       | 内容                                                         |
| ---------- | ------------------------------------------------------------ |
| 主要目标   | 将已有 `ChatServer` 类封装成可直接运行的 `AIChatServer` 服务进程 |
| 涉及模块   | `ChatServer/main.cpp`、`ChatServer/CMakeLists.txt`、`ChatServer/ChatServer.conf`、`ChatServer/required/main函数需求.txt` |
| 依赖模块   | `ChatServer/ChatServer.h`、`ChatServer/ChatServer.cpp`、`AiModelAccessTech/sdk` |
| 第三方依赖 | `gflags`、`spdlog`、`jsoncpp`、`cpp-httplib`、`OpenSSL`、`sqlite3`、`pthread` |
| 构建方式   | CMake 3.10+，C++17，链接已安装的 `ai_chat_sdk` 静态库        |
| 运行入口   | `ChatServer/build/AIChatServer`                              |
| 默认配置   | `ChatServer.conf`，构建时复制到 `ChatServer/build/ChatServer.conf` |

当前设计中，`AIChatServer` 只负责进程级启动和参数管理，真正的 HTTP API、模型初始化和会话处理仍由 `ai_chat_server::ChatServer` 完成：

1. `main.cpp`：解析配置、初始化日志、创建并启动 `ChatServer`；
2. `ChatServer.conf`：提供 gflags 默认配置；
3. `CMakeLists.txt`：生成 `AIChatServer` 可执行文件；
4. `required/main函数需求.txt`：记录本次入口函数的需求来源。

---

## 二、新增 / 修改清单

### 1. 新增 `AIChatServer` 进程入口

- [ChatServer/main.cpp](../ChatServer/main.cpp)
  - 定义服务名 `AIChatServer`，版本号 `1.0.0`。
  - 提供 `-h` / `--help` 查看帮助说明。
  - 提供 `-v` / `--version` 查看版本号。
  - 启动成功后主线程进入等待循环，保持服务进程常驻。
  - 捕获 `SIGINT` / `SIGTERM`，收到退出信号后调用 `server.stop()` 优雅停止服务。

帮助信息包含：

1. 启动命令；
2. 支持的命令行参数；
3. 环境变量说明；
4. 使用示例；
5. `ChatServer` 当前提供的 HTTP API 列表。

### 2. 新增 gflags 参数

- [ChatServer/main.cpp](../ChatServer/main.cpp)
  - 使用 `DEFINE_string`、`DEFINE_int32`、`DEFINE_double` 定义服务启动参数。

| 参数                  | 默认值                                                       | 说明                                                         |
| --------------------- | ------------------------------------------------------------ | ------------------------------------------------------------ |
| `--config_file`       | `ChatServer.conf`                                            | 配置文件路径                                                 |
| `--host`              | `0.0.0.0`                                                    | HTTP 服务绑定地址                                            |
| `--port`              | `8080`                                                       | HTTP 服务端口                                                |
| `--log_level`         | `INFO`                                                       | 日志级别，支持 `TRACE` / `DEBUG` / `INFO` / `WARN` / `ERROR` / `CRITICAL` |
| `--temperature`       | `0.7`                                                        | 模型温度，合法范围 `[0.0, 2.0]`                              |
| `--max_tokens`        | `2048`                                                       | 最大生成 token 数，当前要求不小于 `15`                       |
| `--ollama_model_name` | `deepseek-r1:1.5b`                                           | Ollama 本地模型名                                            |
| `--ollama_model_desc` | `deepseek is a large language model developed by DeepSeek company.` | Ollama 模型描述                                              |
| `--ollama_endpoint`   | `http://127.0.0.1:11434`                                     | Ollama 服务地址                                              |

配置加载顺序：

1. 先从原始 `argv` 中提取 `--config_file`；
2. 再调用 `google::ReadFromFlagsFile()` 读取配置文件；
3. 最后调用 `google::ParseCommandLineFlags()` 解析命令行参数；
4. 命令行参数会覆盖配置文件中的同名配置。

### 3. 新增环境变量读取

- [ChatServer/main.cpp](../ChatServer/main.cpp)
  - API Key 不通过命令行或配置文件传入，而是通过 `std::getenv()` 从环境变量读取。

| 环境变量          | 对应模型           |
| ----------------- | ------------------ |
| `deepseek_apikey` | `deepseek-chat`    |
| `chatgpt_apikey`  | `gpt-4o-mini`      |
| `gemini_apikey`   | `gemini-2.5-flash` |

这样可以避免 API Key 出现在 shell 历史、进程启动参数或默认配置文件中。

### 4. 新增启动校验

- [ChatServer/main.cpp](../ChatServer/main.cpp)
  - `validateConfig(config)` 在创建 `ChatServer` 前检查配置合法性：
    1. `temperature` 必须在 `[0.0, 2.0]` 范围内；
    2. `max_tokens` 必须不小于 `15`；
    3. `deepseek_apikey`、`chatgpt_apikey`、`gemini_apikey` 至少有一个非空；
    4. `ollama_model_name`、`ollama_model_desc`、`ollama_endpoint` 均不能为空。

当前校验是进程级启动约束。即使只计划使用 Ollama，本版本仍要求至少设置一个云端 API Key 环境变量。

### 5. 新增默认配置文件

- [ChatServer/ChatServer.conf](../ChatServer/ChatServer.conf)
  - 使用 gflags 支持的 `--flag=value` 格式保存默认配置：

```text
--config_file=ChatServer.conf
--host=0.0.0.0
--port=8080
--log_level=INFO
--temperature=0.7
--max_tokens=2048
--ollama_model_name=deepseek-r1:1.5b
--ollama_model_desc=deepseek is a large language model developed by DeepSeek company.
--ollama_endpoint=http://127.0.0.1:11434
```

该文件主要用于本地开发和默认部署。需要调整端口、日志级别或 Ollama 模型时，可以直接修改配置文件，也可以在启动命令中临时覆盖。

### 6. 新增独立构建脚本

- [ChatServer/CMakeLists.txt](../ChatServer/CMakeLists.txt)
  - 新增项目 `AIChatServer`。
  - 编译目标包含：
    1. `main.cpp`；
    2. `ChatServer.cpp`。
  - 设置 C++17 和 Debug 构建类型。
  - 定义 `CPPHTTPLIB_OPENSSL_SUPPORT`，让 `cpp-httplib` 支持 HTTPS。
  - 定义 `AI_CHAT_SERVER_SOURCE_WWW_DIR`，用于运行时直接查找源码中的前端静态资源目录。
  - 链接 `ai_chat_sdk`、`jsoncpp`、`fmt`、`spdlog`、`gflags`、`OpenSSL::SSL`、`OpenSSL::Crypto`、`sqlite3`、`pthread`。
  - 使用 `configure_file(... COPYONLY)` 将 `ChatServer.conf` 复制到构建目录。

### 7. 保留 main 函数需求说明

- [ChatServer/required/main函数需求.txt](../ChatServer/required/main函数需求.txt)
  - 记录本次 `main.cpp` 的输入需求，包括：
    1. gflags 参数定义；
    2. 配置文件加载；
    3. API Key 从环境变量读取；
    4. 参数安全检测；
    5. 帮助说明和版本输出。
  - 该文件不参与编译和运行，只作为需求记录。

---

## 三、启动链路说明

### 1. 进程启动链路

```mermaid
flowchart TD
    Main["main()"]
    HelpVersion["检查 -h 或 -v"]
    ConfigPath["读取 --config_file"]
    FileCheck["检查配置文件是否存在"]
    ConfigFile["ReadFromFlagsFile() 读取配置文件"]
    ParseFlags["ParseCommandLineFlags() 解析命令行"]
    Logger["初始化 ChatServer 日志"]
    BuildConfig["buildServerConfig() 组装 ServerConfig"]
    Validate["validateConfig() 校验配置"]
    Signal["注册 SIGINT 和 SIGTERM"]
    CreateServer["创建 ChatServer"]
    StartServer["server.start()"]
    WaitLoop["主线程等待退出信号"]
    StopServer["server.stop()"]

    Main --> HelpVersion
    HelpVersion --> ConfigPath
    ConfigPath --> FileCheck
    FileCheck --> ConfigFile
    ConfigFile --> ParseFlags
    ParseFlags --> Logger
    Logger --> BuildConfig
    BuildConfig --> Validate
    Validate --> Signal
    Signal --> CreateServer
    CreateServer --> StartServer
    StartServer --> WaitLoop
    WaitLoop --> StopServer
```

### 2. 配置来源关系

```mermaid
flowchart TD
    DefaultFlags["main.cpp 中的 gflags 默认值"]
    ConfigFile["ChatServer.conf"]
    CommandLine["命令行参数"]
    EnvVars["API Key 环境变量"]
    ServerConfig["ServerConfig"]
    ChatServer["ChatServer"]

    DefaultFlags --> ConfigFile
    ConfigFile --> CommandLine
    CommandLine --> ServerConfig
    EnvVars --> ServerConfig
    ServerConfig --> ChatServer
```

核心规则：

1. `main.cpp` 中的 gflags 默认值提供兜底；
2. `ChatServer.conf` 覆盖默认值；
3. 命令行参数覆盖配置文件；
4. API Key 单独来自环境变量，不写入配置文件；
5. 最终组装为 `ServerConfig` 后传给 `ChatServer`。

---

## 四、踩坑记录

每条按「现象 → 原因 → 修复 → 经验」整理。

### 坑 1：配置文件路径必须先于 gflags 完整解析

- **现象**：如果先完整解析 gflags，再读取配置文件，就无法稳定支持 `--config_file=xxx` 指定自定义配置文件，也容易破坏“命令行覆盖配置文件”的语义。
- **原因**：配置文件路径本身也是一个 flag，但读取配置文件之前必须先知道这个路径。
- **修复**：先通过 `getConfigPathFromArgs(argc, argv)` 从原始参数中提取配置文件路径，再读取配置文件，最后解析命令行参数：

```cpp
google::ReadFromFlagsFile(configPath, argv[0], false);
google::ParseCommandLineFlags(&argc, &argv, true);
```

- **经验**：当配置文件路径也由命令行指定时，需要把“定位配置文件”和“解析全部参数”拆成两个阶段。

### 坑 2：默认配置文件需要复制到运行目录

- **现象**：在构建目录直接运行 `./AIChatServer` 时，如果当前目录没有 `ChatServer.conf`，程序会报 `Config file not found` 并退出。
- **原因**：默认 `--config_file=ChatServer.conf` 是相对路径，程序会从当前运行目录查找配置文件。
- **修复**：在 `CMakeLists.txt` 中使用：

```cmake
configure_file(${PROJECT_SOURCE_DIR}/ChatServer.conf ${CMAKE_BINARY_DIR}/ChatServer.conf COPYONLY)
```

- **经验**：可执行文件依赖默认配置文件时，构建脚本应同步复制配置，减少手动部署步骤。

---

## 五、验证记录

### 1. 构建 `AIChatServer`

进入 `ChatServer` 目录后执行：

```bash
mkdir -p build
cd build
cmake ..
make
```

预期结果：

1. 生成 `ChatServer/build/AIChatServer`；
2. `ChatServer.conf` 被复制到 `ChatServer/build/ChatServer.conf`；
3. 链接阶段能找到已安装的 `ai_chat_sdk`、`jsoncpp`、`spdlog`、`gflags`、`OpenSSL`、`sqlite3` 等依赖。

### 2. 查看帮助和版本

```bash
./AIChatServer --help
./AIChatServer --version
```

预期结果：

1. `--help` 输出启动参数、环境变量、使用示例和 HTTP API 列表；
2. `--version` 输出 `AIChatServer version 1.0.0`。

### 3. 使用默认配置启动

```bash
deepseek_apikey=sk-xxx ./AIChatServer
```

也可以显式指定配置文件并覆盖端口：

```bash
deepseek_apikey=sk-xxx ./AIChatServer --config_file=./ChatServer.conf --port=9000
```

预期结果：

1. 日志打印 `AIChatServer started on 0.0.0.0:8080` 或覆盖后的地址端口；
2. 访问 `GET /api/models` 可以返回可用模型列表；
3. 按 `Ctrl+C` 后触发 `SIGINT`，服务调用 `server.stop()` 并退出。