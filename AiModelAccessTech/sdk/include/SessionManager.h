#pragma once

#include <unordered_map>
#include <string>
#include <mutex>
#include <atomic>
#include <memory>
#include "common.h"

namespace ai_chat_sdk
{
    class SessionManager
    {
    public:
        // 创建会话, 需要指定模型名称
        std::string createSession(const std::string &modelName);
        // 通过会话ID获取会话信息
        std::shared_ptr<Session> getSession(const std::string &sessionId) const;
        // 往会话中添加消息
        bool addMessage(const std::string &sessionId, const Message &message);
        // 获取某个会话的所有历史消息
        std::vector<Message> getHistoryMessages(const std::string &sessionId) const;
        // 获取所有会话列表
        std::vector<std::string> getSessionsLists() const;
        // 删除会话
        bool deleteSession(const std::string &sessionId);
        // 更新会话的时间戳
        bool updateSessionTimestamp(const std::string &sessionId);
        // 清空所有会话
        void clearAllSessions();
        // 获取会话数量
        int64_t getSessionCount() const;
    private:
        // 生成会话ID  格式: session_时间戳_会话计数
        std::string generateSessionId();
        // 生成消息ID  格式: msg_时间戳_消息计数
        std::string generateMessageId(size_t messageCounter);
    private:
        // 管理所有会话信息 <会话ID, 会话信息>
        std::unordered_map<std::string, std::shared_ptr<Session>> _sessions;
        // 互斥锁
        mutable std::mutex _mutex;
        // 记录所有会话数量
        static std::atomic<int64_t> _sessionIdCounter;

    };
}