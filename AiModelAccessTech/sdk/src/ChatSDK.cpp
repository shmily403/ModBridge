#include "../include/ChatSDK.h"
#include "../include/DeepSeekProvider.h"
#include "../include/ChatGPTProvider.h"
#include "../include/GeminiProvider.h"
#include "../include/OllamaLLMProvider.h"
#include <map>
#include <unordered_set>

namespace ai_chat_sdk
{
    namespace
    {
        bool isSupportedAPIModel(const std::string &modelName)
        {
            return modelName == "deepseek-v4-pro"
                || modelName == "gpt-4o-mini"
                || modelName == "gemini-2.5-flash";
        }

        std::map<std::string, std::string> buildRequestParam(const std::shared_ptr<Config> &config)
        {
            std::map<std::string, std::string> requestParam;
            if(!config)
            {
                return requestParam;
            }

            requestParam["temperature"] = std::to_string(config->_temperature);
            if(config->_modelName == "gpt-4o-mini")
            {
                requestParam["max_output_tokens"] = std::to_string(config->_max_tokens);
            }
            else if(std::dynamic_pointer_cast<OllamaConfig>(config))
            {
                requestParam["num_ctx"] = std::to_string(config->_max_tokens);
            }
            else
            {
                requestParam["max_tokens"] = std::to_string(config->_max_tokens);
            }
            return requestParam;
        }
    }

    // 初始化模型
    bool ChatSDK::initModels(const std::vector<std::shared_ptr<Config>> &configs)
    {
        if(configs.empty())
        {
            ERR("initModels failed, configs is empty");
            return false;
        }

        // 注册所支持的模型
        registerAllProviders(configs);
        // 初始化所支持的模型
        initProviders(configs);

        _isInitialized = false;
        for(const auto &config : configs)
        {
            if(config && _modelConfigs.find(config->_modelName) != _modelConfigs.end())
            {
                _isInitialized = true;
                break;
            }
        }
        return _isInitialized;
    }

    // 创建会话
    std::string ChatSDK::createSession(const std::string &modelName)
    {
        if(!_isInitialized)
        {
            ERR("createSession failed, ChatSDK is not initialized");
            return "";
        }
        if(!_llmManager.isModelAvailable(modelName))
        {
            ERR("createSession failed, modelName: {} is not available", modelName);
            return "";
        }
        return _sessionManager.createSession(modelName);
    }

    // 获取指定会话
    std::shared_ptr<Session> ChatSDK::getSession(const std::string &sessionId)
    {
        return _sessionManager.getSession(sessionId);
    }

    // 获取所有会话列表
    std::vector<std::string> ChatSDK::getSessionList()
    {
        return _sessionManager.getSessionsLists();
    }

    // 删除指定会话
    bool ChatSDK::deleteSession(const std::string &sessionId)
    {
        return _sessionManager.deleteSession(sessionId);
    }

    // 获取可用的模型信息
    std::vector<ModelInfo> ChatSDK::getAvailableModels() const
    {
        return _llmManager.getAvailableModels();
    }

    // 发送消息 - 全量返回
    std::string ChatSDK::sendMessage(const std::string &sessionId, const std::string &message)
    {
        if(!_isInitialized)
        {
            ERR("sendMessage failed, ChatSDK is not initialized");
            return "";
        }

        auto session = _sessionManager.getSession(sessionId);
        if(!session)
        {
            ERR("sendMessage failed, sessionId: {} not found", sessionId);
            return "";
        }

        auto configIter = _modelConfigs.find(session->_modelName);
        if(configIter == _modelConfigs.end())
        {
            ERR("sendMessage failed, modelName: {} config not found", session->_modelName);
            return "";
        }

        Message userMessage("user", message);
        if(!_sessionManager.addMessage(sessionId, userMessage))
        {
            ERR("sendMessage failed, add user message failed, sessionId: {}", sessionId);
            return "";
        }

        auto historyMessages = _sessionManager.getHistoryMessages(sessionId);
        auto requestParam = buildRequestParam(configIter->second);
        auto response = _llmManager.sendMessage(session->_modelName, historyMessages, requestParam);
        if(!response.empty())
        {
            _sessionManager.addMessage(sessionId, Message("assistant", response));
        }
        return response;
    }

    // 发送消息 - 增量返回 - 流式响应
    std::string ChatSDK::sendMessageStream(const std::string &sessionId, const std::string &message, std::function<void(const std::string &, bool)> callback)
    {
        if(!_isInitialized)
        {
            ERR("sendMessageStream failed, ChatSDK is not initialized");
            return "";
        }

        auto session = _sessionManager.getSession(sessionId);
        if(!session)
        {
            ERR("sendMessageStream failed, sessionId: {} not found", sessionId);
            return "";
        }

        auto configIter = _modelConfigs.find(session->_modelName);
        if(configIter == _modelConfigs.end())
        {
            ERR("sendMessageStream failed, modelName: {} config not found", session->_modelName);
            return "";
        }

        Message userMessage("user", message);
        if(!_sessionManager.addMessage(sessionId, userMessage))
        {
            ERR("sendMessageStream failed, add user message failed, sessionId: {}", sessionId);
            return "";
        }

        auto historyMessages = _sessionManager.getHistoryMessages(sessionId);
        auto safeCallback = [callback](const std::string &chunk, bool isLast) {
            if(callback)
            {
                callback(chunk, isLast);
            }
        };
        auto response = _llmManager.sendMessageStream(session->_modelName, historyMessages, buildRequestParam(configIter->second), safeCallback);
        if(!response.empty())
        {
            _sessionManager.addMessage(sessionId, Message("assistant", response));
        }
        return response;
    }

    // 注册所有模型
    void ChatSDK::registerAllProviders(const std::vector<std::shared_ptr<Config>> &configs)
    {
        // 1. deepseek
        if(!_llmManager.isModelAvailable("deepseek-v4-pro"))
        {
            auto deepseekProvider = std::make_unique<DeepSeekProvider>();
            _llmManager.registerProvider("deepseek-v4-pro",std::move(deepseekProvider));
            INF("register deepseek-v4-pro provider success");
        }

        // 2. chargpt
        if(!_llmManager.isModelAvailable("gpt-4o-mini"))
        {
            auto chargptProvider = std::make_unique<ChatGPTProvider>();
            _llmManager.registerProvider("gpt-4o-mini",std::move(chargptProvider));
            INF("register gpt-4o-mini provider success");
        }

        // 3. gemini
        if(!_llmManager.isModelAvailable("gemini-2.5-flash"))
        {
            auto geminiProvider = std::make_unique<GeminiProvider>();
            _llmManager.registerProvider("gemini-2.5-flash",std::move(geminiProvider));
            INF("register gemini-2.5-flash provider success");
        }

        // 4. ollama本地接入的模型 -- 模型信息通过用户配置文件获取
        std::unordered_set<std::string> registeredModels;
        for(const auto &config : configs)
        {
            auto ollamaConfig = std::dynamic_pointer_cast<OllamaConfig>(config);
            if(ollamaConfig)
            {
                auto modelName = ollamaConfig->_modelName;
                if(registeredModels.find(modelName) != registeredModels.end())
                {
                    continue;
                }
                registeredModels.insert(ollamaConfig->_modelName);
                if(!_llmManager.isModelAvailable(modelName))
                {
                    auto ollamaProvider = std::make_unique<OllamaLLMProvider>();
                    _llmManager.registerProvider(ollamaConfig->_modelName,std::move(ollamaProvider));
                    INF("register {} ollama provider success", ollamaConfig->_modelName);
                }
            }
        }
    }

    // 初始化所支持的模型
    void ChatSDK::initProviders(const std::vector<std::shared_ptr<Config>> &configs)
    {
        for(const auto &config : configs)
        {
            if(!config)
            {
                ERR("unsupported model config: config is null");
                continue;
            }

            if(auto apiConfig = std::dynamic_pointer_cast<APIConfig>(config))
            {
                if(isSupportedAPIModel(apiConfig->_modelName))
                {
                    initAPIProviders(apiConfig->_modelName, apiConfig);
                }
                else
                {
                    ERR("unsupported model: {}", apiConfig->_modelName);
                }
            }
            else if(auto ollamaConfig = std::dynamic_pointer_cast<OllamaConfig>(config))
            {
                initOllamaProviders(ollamaConfig->_modelName, ollamaConfig);
            }
            else
            {
                ERR("unsupported model: {}", config->_modelName);
            }
        }
    }

    // 初始化API模型
    void ChatSDK::initAPIProviders(const std::string &modelName, const std::shared_ptr<APIConfig> &configs)
    {
        if(!configs)
        {
            ERR("init {} api provider failed, config is null", modelName);
            return;
        }

        std::map<std::string, std::string> modelParam;
        modelParam["apiKey"] = configs->_apiKey;
        modelParam["endpoint"] = configs->_endpoint;

        if(_llmManager.initModel(modelName, modelParam))
        {
            _modelConfigs[modelName] = configs;
            INF("init {} api provider success", modelName);
        }
    }

    // 初始化Ollama模型
    void ChatSDK::initOllamaProviders(const std::string &modelName, const std::shared_ptr<OllamaConfig> &configs)
    {
        if(!configs)
        {
            ERR("init {} ollama provider failed, config is null", modelName);
            return;
        }

        std::map<std::string, std::string> modelParam;
        modelParam["modelName"] = configs->_modelName;
        modelParam["modelDesc"] = configs->_modelDesc;
        modelParam["endpoint"] = configs->_endpoint;

        if(_llmManager.initModel(modelName, modelParam))
        {
            _modelConfigs[modelName] = configs;
            INF("init {} ollama provider success", modelName);
        }
    }
}