#include "../include/LLMManager.h"
#include "../include/util/mylog.h"
#include "../include/common.h"
namespace ai_chat_sdk
{
    bool LLMManager::registerProvider(const std::string &modelName, std::unique_ptr<LLMProvider> provider)
    {
        if(!provider)
        {
            ERR("registerProvider failed, provider is null");
            return false;
        }
        _providers[modelName] = std::move(provider);
        _modelInfos[modelName] = ModelInfo(modelName);
        INF("registerProvider success, modelName: {}", modelName);
        return true;
    }

    bool LLMManager::initModel(const std::string &modelName, const std::map<std::string, std::string> &modelParam)
    {
        auto it = _providers.find(modelName);
        if(it == _providers.end())
        {
            ERR("initModel failed, modelName: {} not found", modelName);
            return false;
        }
        bool isSuccess = it->second->initModel(modelParam);
        if(!isSuccess)
        {
            ERR("initModel failed, modelName: {} initModel failed", modelName);
            return false;
        }
        INF("initModel success, modelName: {}", modelName);
        _modelInfos[modelName]._modelDesc = it->second->getModelDesc();
        _modelInfos[modelName]._endpoint = modelParam.at("endpoint");
        _modelInfos[modelName]._isAvailable = true;
        return true;
    }

    std::vector<ModelInfo> LLMManager::getAvailableModels() const
    {
        std::vector<ModelInfo> availableModels;
        for(const auto &it : _modelInfos)
        {
            if(it.second._isAvailable)
            {
                availableModels.push_back(it.second);
            }
        }
        return availableModels;
    }

    bool LLMManager::isModelAvailable(const std::string &modelName) const
    {
        auto it = _modelInfos.find(modelName);
        if(it == _modelInfos.end())
        {
            ERR("isModelAvailable failed, modelName: {} not found", modelName);
            return false;
        }
        return it->second._isAvailable;
    }

    std::string LLMManager::sendMessage(const std::string &modelName, const std::vector<Message> &messages, const std::map<std::string, std::string> &requestParam)
    {
        auto it = _providers.find(modelName);
        if(it == _providers.end())
        {
            ERR("sendMessage failed, modelName: {} not found", modelName);
            return "";
        }
        if(!it->second->isAvailable())
        {
            ERR("sendMessage failed, modelName: {} is not available", modelName);
            return "";
        }
        return it->second->sendMessage(messages, requestParam);
    }

    std::string LLMManager::sendMessageStream(const std::string &modelName, const std::vector<Message> &messages, const std::map<std::string, std::string> &requestParam, std::function<void(const std::string &, bool)> callback)
    {
        auto it = _providers.find(modelName);
        if(it == _providers.end())
        {
            ERR("sendMessageStream failed, modelName: {} not found", modelName);
            return "";
        }
        if(!it->second->isAvailable())
        {
            ERR("sendMessageStream failed, modelName: {} is not available", modelName);
            return "";
        }
        return it->second->sendMessageStream(messages, requestParam, callback);
    }
}