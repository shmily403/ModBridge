# Ollama 本地接入 DeepSeek 与全量/流式返回测试

> 本次迭代覆盖：新增 `OllamaLLMProvider`，通过本地 Ollama 服务接入 `deepseek-r1:1.5b`，支持 `/api/chat` 的全量返回与流式增量返回；同步调整 `testLLM` 端到端验证本地模型调用链路，并记录接入过程中遇到的解析、端口、参数与 JsonCpp 相关问题。

---

## 一、概览

- 主要目标：实现 `OllamaLLMProvider::sendMessage` 与 `OllamaLLMProvider::sendMessageStream`。
- 接入方式：本地 Ollama HTTP API，默认地址为 `http://127.0.0.1:11434`。
- 测试模型：`deepseek-r1:1.5b`，需提前通过 Ollama 拉取到本机。
- 涉及模块：`sdk/include`、`sdk/src`、`test/`、`docs/`。
- 第三方依赖：`jsoncpp`、`spdlog`（+ `fmt`）、`cpp-httplib`、`OpenSSL`、`gtest`。
- 构建方式：CMake 3.10+，C++17。
- 运行入口：`AiModelAccessTech/test/build/testLLM`。

与 DeepSeek / ChatGPT / Gemini 云端 Provider 不同，Ollama 是本地服务，不需要 API Key；核心配置从 `apiKey + endpoint` 变成了 `modelName + modelDesc + endpoint`。

---

## 二、新增/修改清单

### 1. 新增 `OllamaLLMProvider`

- [AiModelAccessTech/sdk/include/OllamaLLMProvider.h](../AiModelAccessTech/sdk/include/OllamaLLMProvider.h)
  - 新增 `OllamaLLMProvider` 类，继承 `LLMProvider`。
  - 对外实现 `initModel`、`getModelName`、`getModelDesc`、`isAvailable`、`sendMessage`、`sendMessageStream`。
  - 额外保存 `_ollamaModelName` 与 `_ollamaModelDesc`。

- [AiModelAccessTech/sdk/src/OllamaLLMProvider.cpp](../AiModelAccessTech/sdk/src/OllamaLLMProvider.cpp)
  - `initModel` 校验并保存 `modelName`、`modelDesc`、`endpoint`。
  - `sendMessage` 走全量返回：设置 `"stream": false`，调用 `POST /api/chat`，从响应 JSON 的 `message.content` 提取完整回复。
  - `sendMessageStream` 走流式返回：设置 `"stream": true`，使用 `httplib::Request` 的 `response_handler` 和 `content_receiver` 边收边解析，每拿到一个 `message.content` 就触发 `callback(chunk, false)`。
  - 流结束时根据响应里的 `done: true` 设置 `streamFinished = true`，并通过 `callback("", true)` 通知调用方。

### 2. 修改 `testLLM`

- [AiModelAccessTech/test/testLLM.cpp](../AiModelAccessTech/test/testLLM.cpp)
  - 引入 `OllamaLLMProvider.h`。
  - 启用 `TEST(OllamaLLMProvider, TestLLM)`。
  - 测试配置：
    - `modelName = "deepseek-r1:1.5b"`
    - `modelDesc = "deepseek is a large language model developed by DeepSeek company."`
    - `endpoint = "http://127.0.0.1:11434"`
  - 请求参数使用 Ollama 的 `options` 字段：
    - `temperature`
    - `num_ctx`
  - 当前测试启用的是流式路径；全量路径保留在注释里，打开后可直接验证 `sendMessage`。

### 3. 修改 CMake

- [AiModelAccessTech/test/CMakeLists.txt](../AiModelAccessTech/test/CMakeLists.txt)
  - 在 `add_executable(testLLM ...)` 中加入 `../sdk/src/OllamaLLMProvider.cpp`。
  - 继续复用现有 `jsoncpp`、`fmt`、`spdlog`、`gtest`、`OpenSSL` 链接配置。

---

## 三、Ollama `/api/chat` 请求与响应

### 1. 全量返回

全量返回时请求体关键字段如下：

```json
{
  "model": "deepseek-r1:1.5b",
  "messages": [
    {
      "role": "user",
      "content": "你好"
    }
  ],
  "options": {
    "temperature": 0.7,
    "num_ctx": 2048
  },
  "stream": false
}
```

Ollama 返回的是一个完整 JSON 对象，回复文本位于 `message.content`：

```json
{
  "model": "deepseek-r1:1.5b",
  "message": {
    "role": "assistant",
    "content": "你好！很高兴见到你..."
  },
  "done": true
}
```

因此 `sendMessage` 的核心提取路径是：

```cpp
responseBody["message"]["content"].asString()
```

### 2. 流式返回

流式返回时请求体只需要把 `stream` 改成 `true`：

```json
{
  "model": "deepseek-r1:1.5b",
  "messages": [
    {
      "role": "user",
      "content": "你好"
    }
  ],
  "options": {
    "temperature": 0.7,
    "num_ctx": 2048
  },
  "stream": true
}
```

Ollama 的流式响应不是 DeepSeek 云端那种标准 SSE `data: ...\n\n`，而是按行返回的 JSON Lines，每一行都是一个完整 JSON：

```json
{"message":{"role":"assistant","content":"你好"},"done":false}
{"message":{"role":"assistant","content":"！"},"done":false}
{"message":{"role":"assistant","content":""},"done":true,"done_reason":"stop"}
```

所以 `sendMessageStream` 的解析方式与 DeepSeekProvider 不同：

- DeepSeekProvider：按 `\r\n\r\n` / `\n\n` 切 SSE 帧，再剥 `data: ` 前缀。
- OllamaLLMProvider：按 `\n` 切 JSON 行，直接把每行当作 JSON 解析。

---

## 四、流式调用时序

```mermaid
sequenceDiagram
    autonumber
    participant Caller as "调用方/testLLM"
    participant SDK as "OllamaLLMProvider.sendMessageStream"
    participant Lib as "cpp-httplib"
    participant Ollama as "Ollama /api/chat"

    Caller->>SDK: "sendMessageStream(messages, params, callback)"
    SDK->>SDK: "构造 JSON: stream=true"
    SDK->>Lib: "client.send(request)"
    Lib->>Ollama: "POST /api/chat"
    Ollama-->>Lib: "HTTP response headers"
    Lib->>SDK: "response_handler(res)"
    SDK-->>Lib: "status==200 ? true : false"

    loop "每收到一段响应体字节"
        Ollama-->>Lib: "JSON line bytes"
        Lib->>SDK: "content_receiver(data, length, ...)"
        SDK->>SDK: "追加 buffer / 按 \\n 切行 / JsonCpp 解析"
        alt "message.content 存在"
            SDK->>Caller: "callback(content, false)"
        end
        alt "done == true"
            SDK->>Caller: "callback(\"\", true)"
            SDK-->>Lib: "true"
        end
    end

    Lib-->>SDK: "send 返回 Result"
    SDK->>SDK: "检查 Result.error()/gotError/streamFinished"
    SDK-->>Caller: "fullResponse"
```

---

## 五、踩过的坑

### 坑 1：`initModel` 配置项不完整

- 现象：测试一开始就在 `ASSERT_TRUE(provider->initModel(modelParam))` 失败，日志显示 `modelName not found in modelConfig`。
- 原因：Ollama Provider 不使用 API Key，但要求传入 `modelName`、`modelDesc`、`endpoint` 三个字段；测试里最初只传了 `endpoint`。
- 修复：`testLLM` 中补齐：
  - `modelParam["modelName"] = "deepseek-r1:1.5b";`
  - `modelParam["modelDesc"] = "...";`
  - `modelParam["endpoint"] = "http://127.0.0.1:11434";`

### 坑 2：JsonCpp 的 `Json::Value::size()` 不能当字符串长度用

- 现象：全量接口 HTTP 200，响应里明明有 `message.content`，但仍然打印 `extract response content failed`，最终 `response` 是空字符串。
- 原因：对字符串类型的 `Json::Value` 调用 `.size()` 在当前 jsoncpp 里返回 `0`，它主要用于数组/对象元素个数，不等价于 `std::string::size()`。
- 修复：先 `asString()`，再判断字符串是否为空：

```cpp
auto replyContent = responseBody["message"]["content"].asString();
if (!replyContent.empty()) {
    return replyContent;
}
```

### 坑 3：Ollama 流式不是标准 SSE

- 现象：如果照搬 DeepSeekProvider 的 SSE 解析逻辑，按 `\n\n` 切帧、查找 `data: ` 前缀，会解析不到任何有效内容。
- 原因：Ollama `/api/chat` 流式返回的是一行一个 JSON 对象，常见分隔符是单个 `\n`，没有 `data: ` 前缀。
- 修复：`buffer.find("\n")` 找到一行后直接 `reader.parse(chunk, responseBody)`。

### 坑 4：最终 `done: true` 的 chunk 也可能带 `message.content`

- 现象：如果先判断 `done` 并直接返回，最后一个 chunk 里的文本可能被丢掉。
- 原因：虽然当前测试中最后一个 `done: true` chunk 的 `content` 是空字符串，但更稳妥的逻辑应该先提取内容，再处理结束标志。
- 修复：当前实现已按“先提取 `message.content`，再判断 `done`”的顺序处理。

---

## 六、验证记录

### 1. 本地准备

确认 Ollama 服务和模型：

```bash
ollama serve
ollama list
ollama pull deepseek-r1:1.5b
```

如果 `ollama serve` 已作为系统服务运行，则不需要重复启动。

### 2. 构建与运行

进入测试构建目录：

```bash
cd AiModelAccessTech/test/build
make -j4
./testLLM
```

### 3. 全量返回期望现象

打开 `testLLM.cpp` 中 `sendMessage` 路径后，期望看到：

- `OllamaLLMProvider initModel success`
- `requestBodyStr` 中 `"stream": false`
- `sendMessage success, status: 200`
- 输出 `--- 模型回复 ---` 和完整回复文本

### 4. 流式返回期望现象

保持 `sendMessageStream` 路径时，期望看到：

- `requestBodyStr` 中 `"stream": true`
- 多次 `buffer: {... "done":false}` 日志
- 多次 `chunk: ...` 增量输出
- 最后一条 `[DONE]`
- `fullData: ...` 拼接后的完整回复