#include "../include/ChatGPTProvider.h"
#include "../include/util/mylog.h"
#include <jsoncpp/json/json.h>
#include <httplib.h>

namespace ai_chat_sdk
{
    // 初始化模型
    bool ChatGPTProvider::initModel(const std::map<std::string, std::string> &modelConfig)
    {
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
        INF("ChatGPTProvider initModel success, endpoint: {}", _endpoint);
        return true;
    }

    // 检测模型是否有效
    bool ChatGPTProvider::isAvailable() const
    {
        return _isAvailable;
    }

    // 获取模型名称
    std::string ChatGPTProvider::getModelName() const
    {
        return "gpt-4o-mini";
    }

    // 获取模型描述
    std::string ChatGPTProvider::getModelDesc() const
    {
        return "gpt-4o-mini is a powerful AI model that can help you with your questions and tasks.";
    }

    // 发送消息 - 全量返回
    std::string ChatGPTProvider::sendMessage(const std::vector<Message> &messages, const std::map<std::string, std::string> &requestParam)
    {
        // 检测模型是否有效
        if (!_isAvailable)
        {
            ERR("model is not available");
            return "";
        }

        // 构建请求参数
        double temperature = 0.7;
        int max_output_tokens = 2048;
        // 如果用户没有提供具体的参数, 则使用默认值
        if (requestParam.find("temperature") != requestParam.end())
        {
            temperature = std::stod(requestParam.at("temperature"));
        }
        if (requestParam.find("max_output_tokens") != requestParam.end())
        {
            max_output_tokens = std::stoi(requestParam.at("max_output_tokens"));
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
        requestBody["input"] = messageArray;
        requestBody["temperature"] = temperature;
        requestBody["max_output_tokens"] = max_output_tokens;

        // 序列化请求体
        Json::FastWriter fastWriter;
        std::string requestBodyStr = fastWriter.write(requestBody);
        INF("requestBodyStr: {}", requestBodyStr);

        // 发送请求
        httplib::Client client(_endpoint);
        httplib::Headers headers = {
            {"Authorization", "Bearer " + _apiKey},
        };
        client.set_connection_timeout(30);
        client.set_read_timeout(60);
        client.set_proxy("127.0.0.1", 7897);

        auto response = client.Post("/v1/responses", headers, requestBodyStr, "application/json");
        // 解析响应
        if(!response)
        {
            ERR("sendMessage failed, response is null");
            return "";
        }
        if (response->status != 200)
        {
            ERR("send message failed, status: {}, response: {}", response->status, response->body);
            return "";
        }

        // 解析响应
        Json::Value responseBody;
        Json::Reader reader;
        if (!reader.parse(response->body, responseBody))
        {
            ERR("parse response failed, response: {}", response->body);
            return "";
        }

        // 提取响应内容
        if(responseBody.isMember("output") 
        && responseBody["output"].isArray() 
        && responseBody["output"].size() > 0
        && responseBody["output"][0].isMember("content")
        && responseBody["output"][0]["content"].isArray()
        && responseBody["output"][0]["content"].size() > 0
        && responseBody["output"][0]["content"][0].isMember("text"))
        {
            return responseBody["output"][0]["content"][0]["text"].asString();
        }

        ERR("parse response failed, response: {}", response->body);
        return "";
    }

    // 发送消息 - 增量返回 - 流式相应
    std::string ChatGPTProvider::sendMessageStream(const std::vector<Message> &messages, const std::map<std::string, std::string> &requestParam, std::function<void(const std::string &, bool)> callback)
    {
        return "";
    }
} // namespace ai_chat_sdk