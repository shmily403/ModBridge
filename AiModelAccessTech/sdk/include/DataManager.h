#pragma once

#include <sqlite3.h>
#include <string>
#include <mutex>
#include <memory>
#include <vector>
#include <cstdint>
#include "common.h"

namespace ai_chat_sdk
{
    class DataManager
    {
    public:
        DataManager(const std::string& dbName);

        // Session 相关操作
        // 插入新会话
        bool insertSession(const Session& session);
        // 获取指定会话信息
        std::shared_ptr<Session> getSession(const std::string& sessionId) const;
        // 更新指定会话时间戳
        bool updateSessionTimestamp(const std::string& sessionId);
        // 删除指定会话
        bool deleteSession(const std::string& sessionId);
        // 获取所有会话ID
        std::vector<std::string> getAllSessionIds() const;
        // 获取所有会话
        std::vector<std::shared_ptr<Session>> getAllSessions() const;
        // 获取会话数量
        int64_t getSessionCount() const;

        // Message 相关操作
        // 插入新消息 (插入消息时, 会更新会话的修改时间戳)
        bool insertMessage(const std::string& sessionId, const Message& message);
        // 获取指定会话历史消息
        std::vector<Message> getMessages(const std::string& sessionId) const;
        // 删除指定会话的所有消息
        bool deleteSessionMessages(const std::string& sessionId);

        ~DataManager();

    private:
        // 初始化数据库 -- 创建数据库表
        bool initDatabase();
        // 执行SQL语句
        bool executeSQL(const std::string& sql);
        bool checkDb() const;
        // 调用方已持有 _mutex
        std::vector<Message> getMessagesUnlocked(const std::string& sessionId) const;
        bool updateSessionTimestampUnlocked(const std::string& sessionId);

    private:
        sqlite3* _db;
        std::string _dbName;
        mutable std::mutex _mutex;
    };
}