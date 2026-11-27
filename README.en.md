# ModBridge · Multi-model chat SDK and web application

[简体中文](README.md)

ModBridge is a C++17 SDK and web application for chatting with DeepSeek, OpenAI, Gemini, and local Ollama models. The SDK exposes a common API across providers and builds as `libai_chat_sdk.a`. The HTTP server exposes REST endpoints and Server-Sent Events (SSE), and serves a browser interface for multi-turn conversations.

## Features and layout

| Directory | Responsibility |
| --- | --- |
| [AiModelAccessTech/sdk](AiModelAccessTech/sdk) | `ChatSDK` exposes the public API. `LLMManager` routes requests to providers. `SessionManager` and `DataManager` manage conversations and persist messages in SQLite. |
| [ChatServer](ChatServer) | cpp-httplib serves JSON APIs, SSE, and static files. gflags loads configuration and spdlog handles logging. |
| [ChatServer/www](ChatServer/www) | HTML, CSS, and JavaScript provide model selection, session history, streaming replies, Markdown rendering, highlighted code, and code copying. |
| [AiModelAccessTech/test](AiModelAccessTech/test) | Interactive Google Test program for multi-turn Ollama streaming through the SDK. |
| [docs](docs) | Implementation notes, setup guides, and API testing records in Chinese. |

## Quick start

The commands below target Ubuntu 24.04. Install the SDK before building the server, which looks for the installed library and headers.

```bash
sudo apt update
sudo apt install -y git curl jq build-essential cmake libssl-dev libjsoncpp-dev \
  libfmt-dev libspdlog-dev libsqlite3-dev libgflags-dev
```

If the single-header edition of [cpp-httplib](https://github.com/yhirose/cpp-httplib) is missing, install `httplib.h` in the compiler's include path:

```bash
curl -fL https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.28.0/httplib.h -o /tmp/modbridge-httplib.h
sudo install -m 644 /tmp/modbridge-httplib.h /usr/local/include/httplib.h
```

```bash
git clone https://github.com/shmily403/ai-model-access-tech.git
cd ai-model-access-tech

cmake -S AiModelAccessTech/sdk -B AiModelAccessTech/sdk/build
cmake --build AiModelAccessTech/sdk/build
sudo cmake --build AiModelAccessTech/sdk/build --target install

cmake -S ChatServer -B ChatServer/build
cmake --build ChatServer/build
```

The SDK installs to `/usr/local/lib/` and `/usr/local/include/ai_chat_sdk/` by default. CMake copies `ChatServer.conf` to `ChatServer/build/`. Keep the original `ChatServer/www` directory accessible at runtime because the server uses its build-time path.

### Run the server

| Provider | Model ID | Configuration |
| --- | --- | --- |
| DeepSeek | `deepseek-v4-pro` | `deepseek_apikey` environment variable |
| OpenAI | `gpt-4o-mini` | `chatgpt_apikey` environment variable |
| Gemini | `gemini-2.5-flash` | `gemini_apikey` environment variable |
| Ollama | `deepseek-r1:1.5b` by default | A running Ollama service and the matching downloaded model |

Server startup requires at least one cloud API key, including when using Ollama through the web app. The OpenAI and Gemini providers use a hardcoded HTTP proxy at `127.0.0.1:7897`, which must be reachable from the server process when using either provider.

```bash
cd ChatServer/build
read -rsp 'DeepSeek API key: ' deepseek_apikey
printf '\n'
export deepseek_apikey
./AIChatServer --host=127.0.0.1
```

Open [http://127.0.0.1:8080](http://127.0.0.1:8080), choose a model, and create a session. Press `Ctrl+C` to stop the server. For Ollama, start the Ollama service and run `ollama pull deepseek-r1:1.5b`, or change `ollama_model_name` and `ollama_endpoint` in the server configuration. The model list reflects provider initialization. A chat request checks whether the configured service and credentials work.

The server reads [ChatServer.conf](ChatServer/ChatServer.conf) from its working directory by default. Use `--config_file` to select a different file. Command-line flags override configuration file values. The defaults are `0.0.0.0:8080` for HTTP and `http://127.0.0.1:11434` for the Ollama endpoint. The SQLite file, `chatDB.db`, is created in the working directory and reused on restart from that directory.

## HTTP API

| Method | Path | Purpose |
| --- | --- | --- |
| GET | `/api/models` | List initialized models |
| POST | `/api/session` | Create a session with the JSON field `model` |
| GET | `/api/sessions` | List sessions |
| GET | `/api/session/{id}/history` | Read session messages |
| DELETE | `/api/session/{id}` | Delete a session and its messages |
| POST | `/api/message` | Send `session_id` and `message` as JSON and read the full reply from `data.response` |
| POST | `/api/message/async` | Send the same JSON body and receive incremental replies as `text/event-stream` |

To try both response modes, use the [curl examples](README.md#http-api) in the Chinese README. SSE encodes reply fragments as JSON strings in `data:` fields, signals completion with `data: [DONE]`, and reports stream failures with `event: error`.

## Tests and SDK integration

Run the existing test program from the repository root:

```bash
sudo apt install -y libgtest-dev
cmake -S AiModelAccessTech/test -B AiModelAccessTech/test/build
cmake --build AiModelAccessTech/test/build
(cd AiModelAccessTech/test/build && ./testLLM)
```

The current test expects all three cloud API keys in the environment and a running Ollama instance at `http://127.0.0.1:11434` with `deepseek-r1:1.5b` installed. It prompts for two messages and prints the streamed replies and session history.

- [SDK public header](AiModelAccessTech/sdk/include/ChatSDK.h)
- [Static library build and integration](docs/静态库编译.md)
- [Server setup and deployment](docs/AIChatServer启动与部署.md)
