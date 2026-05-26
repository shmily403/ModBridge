#include "../include/SessionManager.h"
#include "../include/util/mylog.h"
#include <sstream>
#include <iomanip>
#include <algorithm>

namespace ai_chat_sdk
{
    std::atomic<int64_t> SessionManager::_sessionIdCounter{0};
    std::atomic<int64_t> SessionManager::_messageIdCounter{0};

    SessionManager::SessionManager(const std::string &dbName)
        : _dataManager(dbName)
    {
        // 获取所有会话
        auto sessions = _dataManager.getAllSessions();
        for (auto &session : sessions)
        {
            _sessions[session->_sessionId] = session;
        }
    }

    // 生成会话ID  格式: session_时间戳_会话计数
    std::string SessionManager::generateSessionId()
    {
        int64_t sessionCounter = _sessionIdCounter.fetch_add(1) + 1;
        std::time_t now = std::time(nullptr);

        // 生成会话ID
        std::ostringstream oss;
        // 设置填充字符为0, 宽度为8  eg.session_1716531200_00000001
        oss << "session_" << now << "_" << std::setw(8) << std::setfill('0') << sessionCounter;
        return oss.str();
    }

    // 生成消息ID  格式: msg_时间戳_全局消息计数
    // 使用全局原子计数器, 避免不同会话在同一秒生成相同的 messageId
    std::string SessionManager::generateMessageId()
    {
        int64_t messageCounter = _messageIdCounter.fetch_add(1) + 1;
        std::time_t now = std::time(nullptr);
        std::ostringstream oss;
        oss << "msg_" << now << "_" << std::setw(8) << std::setfill('0') << messageCounter;
        return oss.str();
    }

    // 创建会话, 需要指定模型名称
    std::string SessionManager::createSession(const std::string &modelName)
    {
        // 生成会话ID
        std::string sessionId = generateSessionId();
        // 创建会话, 并设置会话ID
        std::shared_ptr<Session> session = std::make_shared<Session>(modelName);
        session->_sessionId = sessionId;
        session->_createAt = std::time(nullptr);
        session->_updateAt = session->_createAt;

        // 将会话保存到数据库
        if (!_dataManager.insertSession(*session))
        {
            ERR("create session failed, insert database failed, sessionId: {}", sessionId);
            return "";
        }

        std::lock_guard<std::mutex> lock(_mutex);
        _sessions[sessionId] = session;
        return sessionId;
    }

    // 通过会话ID获取会话信息
    std::shared_ptr<Session> SessionManager::getSession(const std::string &sessionId)
    {
        // 先从内存中获取会话信息
        {
            std::lock_guard<std::mutex> lock(_mutex);
            auto it = _sessions.find(sessionId);
            if (it != _sessions.end())
            {
                return it->second;
            }
        }

        // 内存中没有找到会话, 从数据库中获取
        auto session = _dataManager.getSession(sessionId);
        // 如果数据库中找到会话, 则更新内存
        if (session != nullptr)
        {
            std::lock_guard<std::mutex> lock(_mutex);
            // 其他线程可能已经把同一个 session 加载进 _sessions, 这里再检查一次
            auto it = _sessions.find(sessionId);
            if (it != _sessions.end())
            {
                return it->second;
            }
            _sessions[sessionId] = session;
            return session;
        }
        DBG("session not found, sessionId: {}", sessionId);
        return nullptr;
    }

    // 往会话中添加消息
    bool SessionManager::addMessage(const std::string &sessionId, const Message &message)
    {
        if (getSession(sessionId) == nullptr)
        {
            return false;
        }

        std::lock_guard<std::mutex> lock(_mutex);
        auto it = _sessions.find(sessionId);
        if (it == _sessions.end())
        {
            return false;
        }

        // 创建消息
        Message msg(message._role, message._content);
        msg._messageId = generateMessageId();

        // 先落库, 再更新内存, 避免内存存在但数据库缺失。
        if (!_dataManager.insertMessage(sessionId, msg))
        {
            ERR("add message failed, insert database failed, sessionId: {}, messageId: {}", sessionId, msg._messageId);
            return false;
        }

        // 将消息添加到会话中
        it->second->_messages.push_back(msg);
        // 更新会话的修改时间
        it->second->_updateAt = std::time(nullptr);
        INF("add message success, messageId: {}, role: {}, content: {}", msg._messageId, msg._role, msg._content);
        return true;
    }

    // 获取某个会话的所有历史消息
    std::vector<Message> SessionManager::getHistoryMessages(const std::string &sessionId) const  
    {
        std::lock_guard<std::mutex> lock(_mutex);
        auto it = _sessions.find(sessionId);
        if (it != _sessions.end())
        {
            return it->second->_messages;
        }
        return std::vector<Message>();
    }

    // 获取所有会话列表
    std::vector<std::string> SessionManager::getSessionsLists() const
    {
        std::lock_guard<std::mutex> lock(_mutex);

        // 构建一个临时的会话列表
        std::vector<std::pair<std::time_t, std::shared_ptr<Session>>> temp;
        temp.reserve(_sessions.size());
        for (auto it = _sessions.begin(); it != _sessions.end(); ++it)
        {
            temp.emplace_back(std::make_pair(it->second->_updateAt, it->second));
        }
        // 按照会话的修改时间戳降序排序
        std::sort(temp.begin(), temp.end(), [](const std::pair<std::time_t, std::shared_ptr<Session>> &a, const std::pair<std::time_t, std::shared_ptr<Session>> &b) {
            return a.first > b.first;
        });

        // 获取会话ID列表
        std::vector<std::string> sessionIds;
        sessionIds.reserve(temp.size());
        for (auto it = temp.begin(); it != temp.end(); ++it)
        {
            sessionIds.push_back(it->second->_sessionId);
        }
        return sessionIds;
    }

    // 删除会话
    bool SessionManager::deleteSession(const std::string &sessionId)
    {
        if (!_dataManager.deleteSession(sessionId))
        {
            ERR("delete session failed, delete database failed, sessionId: {}", sessionId);
            return false;
        }

        std::lock_guard<std::mutex> lock(_mutex);
        auto it = _sessions.find(sessionId);
        if (it != _sessions.end())
        {
            _sessions.erase(it);
        }
        return true;
    }

    // 更新会话的时间戳
    bool SessionManager::updateSessionTimestamp(const std::string &sessionId)
    {
        if (!_dataManager.updateSessionTimestamp(sessionId))
        {
            ERR("update session timestamp failed, update database failed, sessionId: {}", sessionId);
            return false;
        }

        auto session = _dataManager.getSession(sessionId);
        if (session == nullptr)
        {
            DBG("update session timestamp ignored, session not found, sessionId: {}", sessionId);
            return false;
        }

        std::lock_guard<std::mutex> lock(_mutex);
        auto it = _sessions.find(sessionId);
        if (it != _sessions.end())
        {
            it->second->_updateAt = session->_updateAt;
            return true;
        }
        _sessions[sessionId] = session;
        return true;
    }

    // 清空所有会话
    void SessionManager::clearAllSessions()
    {
        std::vector<std::string> sessionIds = _dataManager.getAllSessionIds();
        {
            std::lock_guard<std::mutex> lock(_mutex);
            for (const auto &item : _sessions)
            {
                if (std::find(sessionIds.begin(), sessionIds.end(), item.first) == sessionIds.end())
                {
                    sessionIds.push_back(item.first);
                }
            }
        }

        for (const auto &sessionId : sessionIds)
        {
            if (!_dataManager.deleteSession(sessionId))
            {
                ERR("clear session failed, sessionId: {}", sessionId);
                continue;
            }

            std::lock_guard<std::mutex> lock(_mutex);
            _sessions.erase(sessionId);
        }
    }
    
    // 获取会话数量
    int64_t SessionManager::getSessionCount() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        return _sessions.size();
    }
}