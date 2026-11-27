# ModBridge · 多模型接入与流式对话平台

[English](README.en.md)

ModBridge 是一个基于 C++17 的大模型接入 SDK 和 Web 对话应用。SDK 通过统一接口接入 DeepSeek、OpenAI、Gemini 和本地 Ollama。服务端提供 REST API 和 SSE 流式响应，可以直接用浏览器体验多轮对话，也可以将 SDK 作为静态库集成到其他 C++ 项目。

## 功能

- **统一模型接入**：各 Provider 实现同一套 `LLMProvider` 接口，由 `LLMManager` 根据会话绑定的模型分发请求。
- **全量与流式回复**：全量接口等待完整回复后返回 JSON。流式接口将上游模型返回的增量内容转换成 SSE 事件，浏览器通过 `fetch` 读取并逐步更新回复。
- **多轮会话与持久化**：支持创建、查询和删除会话。发送消息时携带当前会话历史，SQLite 保存会话和消息，服务重启后可以继续查看。
- **Web 聊天页面**：支持模型选择、历史会话、Markdown 渲染、代码高亮和代码块复制。Markdown 渲染、高亮和 HTML 清理使用通过 CDN 加载的 marked、highlight.js 和 DOMPurify。

## 项目结构

| 目录 | 职责 |
| --- | --- |
| [AiModelAccessTech/sdk](AiModelAccessTech/sdk) | `ChatSDK` 提供统一入口，`LLMManager` 和各 Provider 负责模型接入，`SessionManager` 和 `DataManager` 负责会话管理与 SQLite 持久化。 |
| [ChatServer](ChatServer) | 使用 cpp-httplib 提供 HTTP API、SSE 流式响应与静态文件服务。通过 gflags 加载配置，使用 spdlog 记录日志。 |
| [ChatServer/www](ChatServer/www) | 使用原生 HTML、CSS 和 JavaScript 实现 Web 对话界面。 |
| [AiModelAccessTech/test](AiModelAccessTech/test) | Google Test 测试程序，覆盖 SDK 的 Ollama 多轮流式对话流程。 |
| [docs](docs) | 模块设计、模型接入、构建部署与接口测试记录。 |

## 快速开始

以下命令以 Ubuntu 24.04 为例。服务端通过系统路径查找 SDK 的静态库和头文件，因此先构建并安装 SDK。

### 1. 安装依赖

```bash
sudo apt update
sudo apt install -y git curl jq build-essential cmake libssl-dev libjsoncpp-dev \
  libfmt-dev libspdlog-dev libsqlite3-dev libgflags-dev
```

本项目直接包含头文件 `<httplib.h>`。如果系统中还没有 cpp-httplib 的单头文件版，可从[上游仓库](https://github.com/yhirose/cpp-httplib)下载并安装到编译器的默认搜索路径：

```bash
curl -fL https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.28.0/httplib.h -o /tmp/modbridge-httplib.h
sudo install -m 644 /tmp/modbridge-httplib.h /usr/local/include/httplib.h
```

### 2. 构建 SDK 和服务端

```bash
git clone https://github.com/shmily403/ai-model-access-tech.git
cd ai-model-access-tech

cmake -S AiModelAccessTech/sdk -B AiModelAccessTech/sdk/build
cmake --build AiModelAccessTech/sdk/build
sudo cmake --build AiModelAccessTech/sdk/build --target install

cmake -S ChatServer -B ChatServer/build
cmake --build ChatServer/build
```

SDK 的构建产物为 `AiModelAccessTech/sdk/build/libai_chat_sdk.a`，默认安装到 `/usr/local/lib/`，公开头文件安装到 `/usr/local/include/ai_chat_sdk/`。服务端可执行文件和配置副本生成在 `ChatServer/build/`。服务端从构建时指定的 `ChatServer/www` 路径读取前端文件，运行时需保持该目录可访问。

### 3. 配置模型并启动

| 接入方式 | 模型 ID | 所需配置 |
| --- | --- | --- |
| DeepSeek | `deepseek-v4-pro` | 环境变量 `deepseek_apikey` |
| OpenAI | `gpt-4o-mini` | 环境变量 `chatgpt_apikey` |
| Gemini | `gemini-2.5-flash` | 环境变量 `gemini_apikey` |
| Ollama | 默认 `deepseek-r1:1.5b` | 可访问的 Ollama 服务，以及对应的已下载模型 |

启动校验要求至少设置一个云端 API Key，包括打算通过 Web 页面体验 Ollama 的情况。当前 OpenAI 和 Gemini Provider 固定使用 `127.0.0.1:7897` 作为 HTTP 代理地址。使用这两个模型时，需要确保服务端进程能访问该地址上的代理。

以下示例使用 DeepSeek，并将服务绑定到本机地址：

```bash
cd ChatServer/build
read -rsp 'DeepSeek API Key: ' deepseek_apikey
printf '\n'
export deepseek_apikey
./AIChatServer --host=127.0.0.1
```

打开 [http://127.0.0.1:8080](http://127.0.0.1:8080)，选择模型后新建会话即可发送消息。按 `Ctrl+C` 停止服务。

需要使用 Ollama 时，先启动 Ollama 服务并执行 `ollama pull deepseek-r1:1.5b`。如果 Ollama 使用其他地址或模型，在服务配置中修改 `ollama_endpoint` 和 `ollama_model_name`。模型列表根据 Provider 的初始化结果生成，实际连通性和鉴权结果以发送消息时的响应为准。

### 服务端配置

程序从工作目录读取 `ChatServer.conf`，也可以通过 `--config_file=/path/to/ChatServer.conf` 指定文件。命令行参数覆盖配置文件中的同名项。API Key 从同名环境变量读取。

| 配置项 | 默认值 | 用途 |
| --- | --- | --- |
| `host` | `0.0.0.0` | HTTP 监听地址，本机体验时可设为 `127.0.0.1` |
| `port` | `8080` | HTTP 监听端口 |
| `log_level` | `INFO` | 日志级别，例如 `DEBUG`、`WARN`、`ERROR` |
| `temperature` | `0.7` | 采样温度，启动校验范围为 `[0.0, 2.0]` |
| `max_tokens` | `2048` | 云端模型的输出 token 上限，Ollama 将该值用于 `num_ctx`。启动校验要求至少为 15 |
| `ollama_model_name` | `deepseek-r1:1.5b` | Ollama 中的模型名称 |
| `ollama_model_desc` | 见配置文件 | 模型列表显示的描述 |
| `ollama_endpoint` | `http://127.0.0.1:11434` | Ollama 服务地址 |

SQLite 数据库 `chatDB.db` 位于启动时的工作目录。使用上述命令时，数据库位于 `ChatServer/build/chatDB.db`，从同一目录重启会继续使用这份数据。

## HTTP API

| 方法 | 路径 | 用途 |
| --- | --- | --- |
| GET | `/api/models` | 获取已初始化的模型 |
| POST | `/api/session` | 根据 JSON 字段 `model` 创建会话 |
| GET | `/api/sessions` | 获取会话列表 |
| GET | `/api/session/{id}/history` | 获取会话历史消息 |
| DELETE | `/api/session/{id}` | 删除会话及其历史消息 |
| POST | `/api/message` | 发送 `session_id` 和 `message`，从 `data.response` 读取完整回复 |
| POST | `/api/message/async` | 接收相同请求体，以 `text/event-stream` 返回回复增量 |

服务启动后，在另一个终端运行以下命令。若配置了其他模型，将示例中的 `deepseek-v4-pro` 替换为模型列表中对应的 `name`。

```bash
base_url=http://127.0.0.1:8080
curl -fsS "$base_url/api/models"

session_id=$(curl -fsS "$base_url/api/session" \
  -H 'Content-Type: application/json' \
  -d '{"model":"deepseek-v4-pro"}' | jq -er '.data.session_id')

curl -fsS "$base_url/api/message" \
  -H 'Content-Type: application/json' \
  --data "$(jq -nc --arg id "$session_id" '{session_id:$id,message:"用一句话解释什么是 SSE。"}')"

curl -fsSN "$base_url/api/message/async" \
  -H 'Content-Type: application/json' \
  --data "$(jq -nc --arg id "$session_id" '{session_id:$id,message:"举一个实际使用场景。"}')"
```

普通 JSON 响应包含 `success` 和 `message`，有返回数据时还包含 `data`。SSE 将每段增量编码为 `data:` 字段中的 JSON 字符串，正常结束时发送 `data: [DONE]`，流式处理失败时发送 `event: error`。

## 测试与文档

从仓库根目录构建并运行现有测试：

```bash
sudo apt install -y libgtest-dev
cmake -S AiModelAccessTech/test -B AiModelAccessTech/test/build
cmake --build AiModelAccessTech/test/build
(cd AiModelAccessTech/test/build && ./testLLM)
```

当前测试需要提前导出三个云端 API Key，并在 `http://127.0.0.1:11434` 启动已下载 `deepseek-r1:1.5b` 的 Ollama 服务。测试运行时会提示输入两轮消息，并输出流式回复和历史记录。

- [ChatSDK 统一入口](docs/ChatSDK统一入口.md) · [静态库编译与集成](docs/静态库编译.md)
- [服务端启动与部署](docs/AIChatServer启动与部署.md) · [HTTP 与 SSE 实现](docs/ChatServer服务模块.md) · [API 测试记录](docs/API接口测试.md)
- [会话管理](docs/会话管理模块.md) · [数据持久化](docs/数据管理模块.md) · [Web 页面实现](docs/前端页面模块.md)
