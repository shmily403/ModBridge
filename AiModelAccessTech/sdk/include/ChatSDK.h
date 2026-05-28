#pragma once

#include "common.h"
#include "SessionManager.h"
#include "LLMManager.h"
#include "../include/util/mylog.h"
#include <functional>
#include <memory>
#include <unordered_map>

namespace ai_chat_sdk
{
    class ChatSDK
    {
    public:
        // 初始化模型
        bool initModels(const std::vector<std::shared_ptr<Config>> &configs);
        // 创建会话
        std::string createSession(const std::string &modelName);
        // 获取指定会话
        std::shared_ptr<Session> getSession(const std::string &sessionId);
        // 获取所有会话列表
        std::vector<std::string> getSessionList();
        // 删除指定会话
        bool deleteSession(const std::string &sessionId);
        // 获取可用的模型信息
        std::vector<ModelInfo> getAvailableModels() const;
        // 发送消息 - 全量返回
        std::string sendMessage(const std::string &sessionId, const std::string &message);
        // 发送消息 - 增量返回 - 流式响应
        std::string sendMessageStream(const std::string &sessionId, const std::string &message, std::function<void(const std::string &, bool)> callback);
        
    private:
        // 注册所有模型
        void registerAllProviders(const std::vector<std::shared_ptr<Config>> &configs);
        // 初始化所支持的模型
        void initProviders(const std::vector<std::shared_ptr<Config>> &configs);
        // 初始化API模型
        void initAPIProviders(const std::string &modelName, const std::shared_ptr<APIConfig> &configs);
        // 初始化Ollama模型
        void initOllamaProviders(const std::string &modelName, const std::shared_ptr<OllamaConfig> &configs);

    private:
        bool _isInitialized = false;  // 是否已初始化
        std::unordered_map<std::string, std::shared_ptr<Config>> _modelConfigs;  // 模型配置
        LLMManager _llmManager;
    public: // 用于测试, 实际项目中需要移除
        SessionManager _sessionManager;
    };
}