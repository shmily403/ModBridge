#pragma once

#include <string>
#include <map>
#include <vector>
#include <functional>
#include "common.h"
#include "LLMProvider.h"

namespace ai_chat_sdk
{
    // OllamaLLMProvider类
    class OllamaLLMProvider : public LLMProvider
    {
    public:
        // 初始化模型
        bool initModel(const std::map<std::string, std::string> &modelConfig) override;
        // 获取模型名称
        std::string getModelName() const override;
        // 获取模型描述
        std::string getModelDesc() const override;
        // 检测模型是否有效
        bool isAvailable() const override;
        // 发送消息 - 全量返回
        std::string sendMessage(const std::vector<Message> &messages, const std::map<std::string, std::string> &requestParam) override;
        // 发送消息 - 增量返回 - 流式相应
        std::string sendMessageStream(const std::vector<Message> &messages,
                               const std::map<std::string, std::string> &requestParam,
                               std::function<void(const std::string &, bool)> callback) override; // callback: 对模型返回的增量数据如何处理, 第一个参数为增量数据, 第二个参数为是否为最后一个增量数据
    
    protected:
        std::string _ollamaModelName;
        std::string _ollamaModelDesc;
    };
}