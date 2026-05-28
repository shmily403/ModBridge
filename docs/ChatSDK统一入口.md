# ChatSDK 统一入口与踩坑记录

> 本次迭代覆盖：新增 `ChatSDK` 统一入口，将模型注册 / 初始化、会话管理、普通消息发送、流式消息发送串成一条对外使用链路；同时补充 API / Ollama 配置结构，接入 `testLLM` 端到端验证，并记录实现过程中遇到的类型转换、初始化顺序、日志级别、环境变量和调试问题。

---

## 一、概览

| 维度       | 内容                                                         |
| ---------- | ------------------------------------------------------------ |
| 主要目标   | 提供 SDK 顶层入口 `ChatSDK`，让调用方不再直接拼接 `LLMManager`、`SessionManager` 和具体 Provider |
| 涉及模块   | `sdk/include`、`sdk/src`、`test/`、`docs/`                   |
| 核心类     | `ChatSDK`、`LLMManager`、`SessionManager`、`Config`、`APIConfig`、`OllamaConfig` |
| 第三方依赖 | `jsoncpp`、`spdlog`（+`fmt`）、`cpp-httplib`、`OpenSSL`、`sqlite3`、`gtest` |
| 构建方式   | CMake 3.10+，C++17                                           |
| 运行入口   | `AiModelAccessTech/test/build/testLLM`                       |

当前设计中，`ChatSDK` 作为应用层调用入口，内部持有：

1. `_llmManager`：负责不同模型 Provider 的注册、初始化和请求分发；
2. `_sessionManager`：负责会话创建、历史消息保存、消息落库和会话列表管理；
3. `_modelConfigs`：保存模型名到配置对象的映射，发送消息时用于生成请求参数。

---

## 二、新增 / 修改清单

### 1. 新增 `ChatSDK`

- [AiModelAccessTech/sdk/include/ChatSDK.h](../AiModelAccessTech/sdk/include/ChatSDK.h)
  - 新增 `ChatSDK` 类，作为 SDK 对外统一入口。
  - 对外提供：
    1. `initModels`：初始化模型配置；
    2. `createSession`：创建指定模型的会话；
    3. `getSession`：获取指定会话；
    4. `getSessionList`：获取会话 ID 列表；
    5. `deleteSession`：删除会话；
    6. `getAvailableModels`：获取当前可用模型列表；
    7. `sendMessage`：发送普通请求，等待完整回复；
    8. `sendMessageStream`：发送流式请求，通过 callback 返回增量内容。
  - `getAvailableModels()` 返回值调整为 `std::vector<ModelInfo>`，与 `LLMManager::getAvailableModels()` 保持一致。

- [AiModelAccessTech/sdk/src/ChatSDK.cpp](../AiModelAccessTech/sdk/src/ChatSDK.cpp)
  - `initModels(configs)`：
    1. 判空保护；
    2. 调用 `registerAllProviders(configs)` 注册内置 API Provider 和 Ollama Provider；
    3. 调用 `initProviders(configs)` 初始化传入配置对应的模型；
    4. 根据 `_modelConfigs` 是否写入成功判断 SDK 是否初始化成功。
  - `registerAllProviders(configs)`：
    1. 注册 `deepseek-chat`；
    2. 注册 `gpt-4o-mini`；
    3. 注册 `gemini-2.5-flash`；
    4. 遍历 `OllamaConfig`，按本地模型名动态注册 `OllamaLLMProvider`。
  - `initProviders(configs)`：
    1. 使用 `std::dynamic_pointer_cast<APIConfig>` / `std::dynamic_pointer_cast<OllamaConfig>` 区分配置类型；
    2. API 模型只接受当前支持的 `deepseek-chat`、`gpt-4o-mini`、`gemini-2.5-flash`；
    3. Ollama 模型按配置中的 `_modelName` 初始化。
  - `sendMessage` / `sendMessageStream`：
    1. 检查 SDK 是否初始化；
    2. 获取会话与模型配置；
    3. 将用户消息写入 `SessionManager`；
    4. 获取完整历史消息；
    5. 根据模型类型生成请求参数；
    6. 通过 `LLMManager` 分发到对应 Provider；
    7. 若模型返回非空内容，则把 assistant 回复写入会话历史。

### 2. 调整配置结构

- [AiModelAccessTech/sdk/include/common.h](../AiModelAccessTech/sdk/include/common.h)
  - `Config` 增加虚析构：

```cpp
virtual ~Config() = default;
```

  这样 `std::shared_ptr<Config>` 可以安全地通过 `dynamic_pointer_cast` 转回 `APIConfig` 或 `OllamaConfig`。

  - `APIConfig` 增加 `_endpoint`：

```cpp
struct APIConfig : Config
{
    std::string _apiKey;
    std::string _endpoint;
};
```

  Provider 的 `initModel` 都需要 `apiKey` / `endpoint` 这类参数，配置结构必须能表达完整初始化信息。

  - 新增 `OllamaConfig`：

```cpp
struct OllamaConfig : Config
{
    std::string _modelDesc;
    std::string _endpoint;
};
```

  `OllamaConfig` 复用基类 `Config::_modelName`，避免派生类重复声明同名字段造成访问结果不一致。

### 3. 调整 `LLMManager` 日志语义

- [AiModelAccessTech/sdk/src/LLMManager.cpp](../AiModelAccessTech/sdk/src/LLMManager.cpp)
  - `isModelAvailable(modelName)` 在模型不存在时仍返回 `false`，但日志从 `ERR` 调整为 `DBG`。
  - 原因是 `ChatSDK::registerAllProviders` 会在注册前调用 `isModelAvailable` 做探测。首次注册时模型本来就不存在，这是正常流程，不应打印 error。

### 4. 接入 `testLLM`

- [AiModelAccessTech/test/testLLM.cpp](../AiModelAccessTech/test/testLLM.cpp)
  - 引入 `../sdk/include/ChatSDK.h`。
  - 新增 `TEST(ChatSDKTest, sendMessage)` 端到端测试：
    1. 创建 `ChatSDK`；
    2. 构造 `deepseek-chat`、`gpt-4o-mini`、`gemini-2.5-flash`、`deepseek-r1:1.5b` 四类配置；
    3. 调用 `chatSDK->initModels(configs)` 初始化；
    4. 创建会话；
    5. 使用 `sendMessageStream` 发送两轮消息；
    6. 打印并检查会话历史消息。

### 5. 更新构建配置

- [AiModelAccessTech/test/CMakeLists.txt](../AiModelAccessTech/test/CMakeLists.txt)
  - 在 `add_executable(testLLM ...)` 中加入：
    1. `../sdk/src/SessionManager.cpp`；
    2. `../sdk/src/DataManager.cpp`；
    3. `../sdk/src/ChatSDK.cpp`。
  - 链接库增加 `sqlite3`，用于支持 `DataManager` 的 SQLite 持久化。

---

## 三、调用链路说明

### 1. 初始化链路

```mermaid
sequenceDiagram
    autonumber
    participant Test as "testLLM"
    participant SDK as "ChatSDK"
    participant Manager as "LLMManager"
    participant Provider as "LLMProvider"

    Test->>SDK: "initModels(configs)"
    SDK->>SDK: "registerAllProviders(configs)"
    SDK->>Manager: "registerProvider(modelName, provider)"
    SDK->>SDK: "initProviders(configs)"
    SDK->>Manager: "initModel(modelName, modelParam)"
    Manager->>Provider: "initModel(modelParam)"
    Provider-->>Manager: "true / false"
    Manager-->>SDK: "true / false"
    SDK->>SDK: "保存成功初始化的 config"
    SDK-->>Test: "_isInitialized"
```

初始化完成后，只有真正初始化成功的模型配置会写入 `_modelConfigs`。后续发送消息时，`ChatSDK` 依赖 `_modelConfigs` 生成请求参数。

### 2. 普通消息链路

```text
ChatSDK::sendMessage
↓
SessionManager::addMessage(role=user)
↓
SessionManager::getHistoryMessages
↓
LLMManager::sendMessage
↓
具体 Provider::sendMessage
↓
SessionManager::addMessage(role=assistant)
```

普通消息是全量返回。调用方会等模型完整响应返回后，才拿到 `std::string response`。

### 3. 流式消息链路

```text
ChatSDK::sendMessageStream
↓
SessionManager::addMessage(role=user)
↓
SessionManager::getHistoryMessages
↓
LLMManager::sendMessageStream
↓
具体 Provider::sendMessageStream
↓
callback(chunk, false) 多次回调
↓
callback("", true) 通知结束
↓
SessionManager::addMessage(role=assistant)
```

流式消息仍会返回完整 `fullResponse`，同时通过 callback 把增量内容实时交给调用方。

---

## 四、踩坑记录

每条按「现象 → 原因 → 修复 → 经验」给出。

### 坑 1：`getAvailableModels()` 返回类型与底层 Manager 不一致

- **现象**：`ChatSDK.h` 最初声明 `getAvailableModels()` 返回 `std::vector<std::shared_ptr<ModelInfo>>`，而 `LLMManager::getAvailableModels()` 返回 `std::vector<ModelInfo>`。
- **原因**：顶层 SDK 的接口设计与已有管理层接口没有对齐，后续实现时需要额外转换，增加不必要复杂度。
- **修复**：将 `ChatSDK::getAvailableModels()` 返回值调整为 `std::vector<ModelInfo>`。
- **经验**：顶层封装不一定要重新设计数据形态；如果只是透传 Manager 的查询结果，应优先保持接口一致。

### 坑 2：`Config` 没有虚函数导致类型转换基础不足

- **现象**：`ChatSDK` 需要把 `std::shared_ptr<Config>` 区分为 `APIConfig` 和 `OllamaConfig`。
- **原因**：`std::dynamic_pointer_cast` 依赖多态基类；如果基类没有虚函数，类型转换无法安全工作。
- **修复**：给 `Config` 增加 `virtual ~Config() = default;`。
- **经验**：当基类指针需要在运行时还原为派生类型时，基类应具备多态能力，通常至少提供虚析构函数。

### 坑 3：Ollama 分支误用 `apiConfig`

- **现象**：处理 `OllamaConfig` 时，日志里访问了 `apiConfig->_modelName`，运行到该分支可能空指针崩溃。
- **原因**：`apiConfig` 只在 API 分支内有效，进入 Ollama 分支时它为空。
- **修复**：Ollama 分支使用 `ollamaConfig->_modelName`，并调用 `initOllamaProviders`。
- **经验**：`if (auto xxx = dynamic_pointer_cast<...>)` 这种写法中，变量作用域和有效性只属于当前分支，不要跨分支复用。

### 坑 4：`OllamaConfig` 重复声明 `_modelName`

- **现象**：`OllamaConfig` 中曾经重新声明 `_modelName`，基类 `Config` 中也有 `_modelName`。
- **原因**：派生类同名字段会遮蔽基类字段。通过 `OllamaConfig` 访问和通过 `Config` 访问可能得到不同值。
- **修复**：删除 `OllamaConfig` 中重复的 `_modelName`，统一复用 `Config::_modelName`。
- **经验**：继承结构里应避免同名字段，尤其是这些字段会参与配置分发、map key 或日志输出时。

### 坑 5：正常注册探测打印 error

- **现象**：每次首次注册模型时，都会看到 `isModelAvailable failed, modelName: xxx not found` 的 error 日志。
- **原因**：`registerAllProviders` 注册前会调用 `isModelAvailable` 判断模型是否已存在；第一次不存在是正常情况。
- **修复**：`LLMManager::isModelAvailable` 找不到模型时仍返回 `false`，但日志降级为 `DBG`。
- **经验**：不是所有失败返回都代表错误。被正常控制流使用的查询函数，应避免在“未命中”时打印 error。

---

## 五、验证记录

### 1. 构建验证

```bash
cmake --build AiModelAccessTech/test/build
```

预期结果：

```text
[100%] Built target testLLM
```

### 2. 运行验证

```bash
AiModelAccessTech/test/build/testLLM
```

运行前需要根据测试选择的模型准备对应环境：

- `deepseek-chat`：需要 `deepseek_apikey`；
- `gpt-4o-mini`：需要 `chatgpt_apikey`；
- `gemini-2.5-flash`：需要 `gemini_apikey`；
- `deepseek-r1:1.5b`：需要本地 Ollama 服务可用，并已拉取对应模型。

### 3. 测试注意事项

- `sendMessage` 是全量返回，终端不会看到中间生成过程。
- `sendMessageStream` 会通过 callback 实时打印增量内容，更适合交互式测试。
- 如果测试只验证某一个模型，建议只创建该模型的会话，避免无关模型配置或环境变量影响判断。
- 当前 `testLLM` 是学习阶段的端到端验证入口，不是严格隔离的单元测试；运行前最好确认数据库、环境变量和本地服务状态。