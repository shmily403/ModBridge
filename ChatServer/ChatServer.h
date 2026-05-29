#pragma once

#include <httplib.h>
#include <atomic>
#include <memory>
#include <ai_chat_sdk/ChatSDK.h>
#include <jsoncpp/json/json.h>
#include <string>

namespace ai_chat_server
{
    // 服务器配置信息
    struct ServerConfig
    {
        std::string _host = "0.0.0.0";
        int _port = 8080;
        std::string _logLevel = "INF";

        // 模型需要的配置信息
        double temperature = 0.7;
        int max_tokens = 2048;

        // API KEY
        std::string _deepseekAPIKey;
        std::string _chatGPTAPIKey;
        std::string _geminiAPIKey;

        // Ollama
        std::string _ollamaModelName;
        std::string _ollamaModelDesc;
        std::string _ollamaEndpoint;
    };

    class ChatServer
    {
    public:
        ChatServer(const ServerConfig& config);
        bool start();
        bool stop();
        bool isRunning() const;
    private:
        // 构造响应
        std::string buildResponse(const std::string& message, bool success, const Json::Value& data = Json::Value());
        // 处理创建会话请求
        void handleCreateSession(const httplib::Request& req, httplib::Response& res);
        // 处理获取会话列表请求
        void handleGetSessionList(const httplib::Request& req, httplib::Response& res);
        // 处理获取模型列表请求
        void handleGetModelList(const httplib::Request& req, httplib::Response& res);
        // 处理删除会话请求
        void handleDeleteSession(const httplib::Request& req, httplib::Response& res);
        // 处理获取历史消息请求
        void handleGetHistoryMessages(const httplib::Request& req, httplib::Response& res);
        // 处理发送消息请求 - 全量返回
        void handleSendMessage(const httplib::Request& req, httplib::Response& res);
        // 处理发送消息请求 - 增量返回
        void handleSendMessageStream(const httplib::Request& req, httplib::Response& res);
        // 设置HTTP路由规则
        void setHttpRoutes();
    private:
        std::unique_ptr<httplib::Server> _chatServer = nullptr;  // HTTP服务器
        std::shared_ptr<ai_chat_sdk::ChatSDK> _chatSDK = nullptr;  // LLM提供者
        ServerConfig _config;
        std::atomic<bool> _isRunning{false};
    };
}