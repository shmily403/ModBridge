# LLMManager 接入与 testLLM

> 本次迭代覆盖：新增 `LLMManager` 统一管理层，支持按模型名注册、初始化、查询与调用不同 `LLMProvider`，并在 `testLLM` 中接入 `OllamaLLMProvider` 完成端到端流式测试。

---

## 一、概览

| 维度       | 内容                                                         |
| ---------- | ------------------------------------------------------------ |
| 主要目标   | 实现 `LLMManager`，跑通 `registerProvider -> initModel -> sendMessageStream -> 流式回复` 全链路 |
| 涉及模块   | `sdk/include`、`sdk/src`、`test/`、`docs/`                   |
| 第三方依赖 | `jsoncpp`、`spdlog`（+`fmt`）、`cpp-httplib`、`OpenSSL`、`gtest` |
| 构建方式   | CMake 3.10+，C++17                                           |
| 运行入口   | `AiModelAccessTech/test/build/testLLM`                       |

---

## 二、新增 / 修改清单

### 1. 新增 `LLMManager`

- `AiModelAccessTech/sdk/include/LLMManager.h`
  - 新增 `LLMManager` 类，作为模型访问统一入口。
  - 内部维护 `_providers`：`std::map<std::string, std::unique_ptr<LLMProvider>>`，用于按模型名保存具体 Provider。
  - 内部维护 `_modelInfos`：`std::map<std::string, ModelInfo>`，用于保存模型名称、描述、endpoint、可用状态等元信息。
  - 对外提供：
    1. `registerProvider`：注册模型提供者；
    2. `initModel`：初始化指定模型；
    3. `getAvailableModels`：获取当前可用模型列表；
    4. `isModelAvailable`：查询指定模型是否可用；
    5. `sendMessage`：通过指定模型发送普通请求；
    6. `sendMessageStream`：通过指定模型发送流式请求。

- `AiModelAccessTech/sdk/src/LLMManager.cpp`
  - `registerProvider(modelName, provider)`：
    1. 判空保护，避免注册空 Provider；
    2. 使用 `std::move(provider)` 将 Provider 所有权交给 `_providers`；
    3. 在 `_modelInfos` 中初始化对应 `ModelInfo`；
    4. 注册成功后输出日志。
  - `initModel(modelName, modelParam)`：
    1. 先检查模型名是否已注册；
    2. 调用底层 Provider 的 `initModel`；
    3. 初始化成功后同步 `_modelDesc`、`_endpoint` 和 `_isAvailable` 到 `_modelInfos`。
  - `sendMessage` / `sendMessageStream`：
    1. 先检查模型是否存在；
    2. 再检查底层 Provider 是否可用；
    3. 最后把请求转发给具体 Provider。

### 2. 测试入口接入 Manager

- `AiModelAccessTech/test/testLLM.cpp`
  - 引入 `../sdk/include/LLMManager.h`。
  - 将原来直接持有 `OllamaLLMProvider` 的测试方式，调整为通过 `LLMManager` 调用：
    1. 创建 `std::shared_ptr<LLMManager>`；
    2. 创建 `std::unique_ptr<OllamaLLMProvider>`；
    3. 调用 `manager->registerProvider("deepseek-r1:1.5b", std::move(provider))` 注册模型；
    4. 调用 `manager->initModel("deepseek-r1:1.5b", modelParam)` 初始化模型；
    5. 调用 `manager->isModelAvailable("deepseek-r1:1.5b")` 验证模型可用；
    6. 调用 `manager->sendMessageStream(...)` 完成流式响应测试。
  - 通过 `writeChunk` 回调打印每个流式 chunk，并在最终返回后断言 `fullData.size() > 0`。

### 3. 构建配置

- `AiModelAccessTech/test/CMakeLists.txt`
  - 在 `add_executable(testLLM ...)` 中加入 `../sdk/src/LLMManager.cpp`。
  - 继续复用已有依赖：`jsoncpp / fmt / spdlog / gtest / OpenSSL::SSL / OpenSSL::Crypto`。
  - 继续通过 `target_compile_definitions(testLLM PRIVATE CPPHTTPLIB_OPENSSL_SUPPORT)` 启用 cpp-httplib 的 HTTPS 能力。

---

## 三、踩坑记录

每条按「现象 → 原因 → 修复 → 经验」给出。

### 坑 1：`getAvailableModels()` 返回的模型信息不完整

- **现象**：模型通过 `LLMManager::initModel` 初始化成功，`isModelAvailable()` 也返回 `true`，但后续通过 `getAvailableModels()` 获取模型列表时，`ModelInfo` 中的 `_modelDesc` 和 `_endpoint` 仍然是空值。
- **原因**：`registerProvider` 阶段只是创建了 `ModelInfo(modelName)`，而模型描述和 endpoint 是在 Provider 的 `initModel(modelParam)` 中才真正写入的；如果 `LLMManager::initModel` 成功后没有把这些信息同步回 `_modelInfos`，管理层保存的元信息就会滞后。
- **修复**：在 `LLMManager::initModel` 成功后，将底层 Provider 的模型描述和配置中的 endpoint 同步进 `_modelInfos`，再把 `_isAvailable` 标记为 `true`。
- **经验**：Manager 层既负责调度 Provider，也负责维护模型列表视图；只更新 Provider 内部状态是不够的，所有对外查询会使用到的元信息都要在 Manager 层同步更新。

---

## 四、复现与运行

```bash
# 1) 构建
cd AiModelAccessTech/test
mkdir -p build && cd build
cmake ..
cmake --build .

# 2) 运行（需要本地 Ollama 服务可用，并已拉取 deepseek-r1:1.5b）
./testLLM
```

预期输出（节选）：

```
[ RUN      ] OllamaLLMProvider.TestLLM
[hh:mm:ss][testLLM][info] ... registerProvider success, modelName: deepseek-r1:1.5b
[hh:mm:ss][testLLM][info] ... OllamaLLMProvider initModel success, modelName: deepseek-r1:1.5b, ...
[hh:mm:ss][testLLM][info] ... initModel success, modelName: deepseek-r1:1.5b
[hh:mm:ss][testLLM][info] ... chunk: 你好
[hh:mm:ss][testLLM][info] ... [DONE]
[hh:mm:ss][testLLM][info] ... fullData: 你好！...
[       OK ] OllamaLLMProvider.TestLLM
```
