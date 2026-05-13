#include "../include/DeepSeekProvider.h"
#include "../include/util/mylog.h"
#include <jsoncpp/json/json.h>
#include <httplib.h>

namespace ai_chat_sdk
{
    bool DeepSeekProvider::initModel(
        const std::map<std::string, std::string> &modelConfig)
    {
        // 初始化 APIKey
        auto apiKey_iter = modelConfig.find("apiKey");
        if (apiKey_iter == modelConfig.end())
        {
            ERR("apiKey not found in modelConfig");
            return false;
        }
        _apiKey = apiKey_iter->second;

        // 初始化Base URL
        auto endpoint_iter = modelConfig.find("endpoint");
        if (endpoint_iter == modelConfig.end())
        {
            ERR("endpoint not found in modelConfig");
            return false;
        }
        _endpoint = endpoint_iter->second;

        _isAvailable = true;
        INF("DeepSeekProvider initModel success, apiKey: {}, endpoint: {}", _apiKey, _endpoint);
        return true;
    }

    // 检测模型是否有效
    bool DeepSeekProvider::isAvailable() const
    {
        return _isAvailable;
    }

    // 获取模型名称
    std::string DeepSeekProvider::getModelName() const
    {
        return "deepseek-chat";
    }

    // 获取模型描述
    std::string DeepSeekProvider::getModelDesc() const
    {
        return "DeepSeek Chat is a powerful AI chatbot that can help you with your questions and tasks.";
    }

    // 发送消息 - 全量返回
    std::string DeepSeekProvider::sendMessage(const std::vector<Message> &messages, const std::map<std::string, std::string> &requestParam)
    {
        // 检测模型是否有效
        if (!_isAvailable)
        {
            ERR("model is not available");
            return "";
        }

        // 构建请求参数
        double temperature = 0.7;
        int maxToken = 2048;
        if (requestParam.find("temperature") != requestParam.end())
        {
            temperature = std::stod(requestParam.at("temperature"));
        }
        if (requestParam.find("maxToken") != requestParam.end())
        {
            maxToken = std::stoi(requestParam.at("maxToken"));
        }

        // 构造历史消息列表
        Json::Value messageArray;
        for (const auto &message : messages)
        {
            Json::Value messageObj;
            messageObj["role"] = message._role;
            messageObj["content"] = message._content;
            messageArray.append(messageObj);
        }

        // 构造请求体
        Json::Value requestBody;
        requestBody["model"] = getModelName();
        requestBody["messages"] = messageArray;
        requestBody["temperature"] = temperature;
        requestBody["max_tokens"] = maxToken;

        // 序列化
        Json::FastWriter fastWriter;
        std::string requestBodyStr = fastWriter.write(requestBody);
        INF("requestBodyStr: {}", requestBodyStr);

        // 使用cpp-httplib发送请求
        httplib::Client client(_endpoint);
        client.set_default_headers({
            {"Authorization", "Bearer " + _apiKey},
            {"Content-Type", "application/json"},
        });
        client.set_connection_timeout(30);
        client.set_read_timeout(30);

        // 发送请求
        auto response = client.Post("/v1/chat/completions", requestBodyStr, "application/json");
        if(!response)
        {
            ERR("sendMessage failed, response is null");
            return "";
        }
        if (response->status != 200)
        {
            ERR("sendMessage failed, status: {}, response: {}", response->status, response->body);
            return "";
        }
        INF("sendMessage success, status: {}, response: {}", response->status, response->body);

        // 解析响应
        Json::Value responseBody;
        Json::Reader reader;
        if (!reader.parse(response->body, responseBody))
        {
            ERR("parse response failed, response: {}", response->body);
            return "";
        }

        // 提取响应内容
        if(responseBody.isMember("choices") && responseBody["choices"].isArray() && responseBody["choices"].size() > 0)
        {
            Json::Value choice = responseBody["choices"][0];
            if(choice.isMember("message") && choice["message"].isMember("content"))
            {
                auto replyContent = choice["message"]["content"].asString();
                INF("content: {}", replyContent);
                return replyContent;
            }
        }
        ERR("extract response content failed, response: {}", response->body);
        return "";
    }

    // 发送消息 - 增量返回 - 流式相应
    std::string DeepSeekProvider::sendMessageStream(const std::vector<Message> &messages, const std::map<std::string, std::string> &requestParam, std::function<void(const std::string &, bool)> callback)
    {
        return "";
    }
} // namespace ai_chat_sdk