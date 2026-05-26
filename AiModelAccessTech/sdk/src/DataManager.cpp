#include "../include/DataManager.h"
#include "../include/util/mylog.h"

namespace ai_chat_sdk
{
    bool DataManager::checkDb() const
    {
        if(_db == nullptr)
        {
            ERR("Database is not open: {}", _dbName);
            return false;
        }
        return true;
    }

    DataManager::DataManager(const std::string& dbName)
        : _dbName(dbName), _db(nullptr)
    {
        if(sqlite3_open(_dbName.c_str(), &_db) != SQLITE_OK)
        {
            ERR("Failed to open database: {}", _dbName);
            _db = nullptr;
            return;
        }
        if(!initDatabase())
        {
            ERR("Failed to initialize database: {}", _dbName);
            sqlite3_close(_db);
            _db = nullptr;
            return;
        }
        INF("Database initialized successfully: {}", _dbName);
    }

    DataManager::~DataManager()
    {
        if(_db)
        {
            sqlite3_close(_db);
        }
    }

    bool DataManager::initDatabase()
    {
        std::string sql = R"(
            CREATE TABLE IF NOT EXISTS sessions (
                session_id TEXT PRIMARY KEY,
                model_name TEXT NOT NULL,
                create_at INTEGER NOT NULL,
                update_at INTEGER NOT NULL
            );
        )";

        // 执行创建表的SQL语句
        if(!executeSQL(sql))
        {
            ERR("Failed to create sessions table: {}", _dbName);
            return false;
        }

        // 创建消息表
        sql = R"(
            CREATE TABLE IF NOT EXISTS messages (
                message_id TEXT PRIMARY KEY,
                session_id TEXT NOT NULL,
                role TEXT NOT NULL,
                content TEXT NOT NULL,
                timestamp INTEGER NOT NULL,
                FOREIGN KEY (session_id) REFERENCES sessions (session_id) ON DELETE CASCADE
            );
        )";

        if(!executeSQL(sql))
        {
            ERR("Failed to create messages table: {}", _dbName);
            return false;
        }

        sql = R"(
            PRAGMA foreign_keys = ON;
        )";

        if(!executeSQL(sql))
        {
            ERR("Failed to set foreign keys: {}", _dbName);
            return false;
        }

        return true;
    }

    bool DataManager::executeSQL(const std::string& sql)
    {
        if(nullptr == _db)
        {
            ERR("Database is not open");
            return false;
        }
        char* errorMsg = nullptr;
        int result = sqlite3_exec(_db, sql.c_str(), nullptr, nullptr, &errorMsg);
        if(result != SQLITE_OK)
        {
            ERR("Failed to execute SQL: {}", errorMsg);
            sqlite3_free(errorMsg);
            return false;
        }
        sqlite3_free(errorMsg);
        return true;
    }

    // 插入新会话
    bool DataManager::insertSession(const Session& session)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if(!checkDb())
        {
            return false;
        }
        std::string sql = R"(
            INSERT INTO sessions (session_id, model_name, create_at, update_at)
            VALUES (?, ?, ?, ?);
        )";
        
        sqlite3_stmt* stmt = nullptr;
        if(sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK)
        {
            ERR("Failed to prepare statement: {}", sqlite3_errmsg(_db));
            return false;
        }
        sqlite3_bind_text(stmt, 1, session._sessionId.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, session._modelName.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 3, static_cast<int64_t>(session._createAt));
        sqlite3_bind_int64(stmt, 4, static_cast<int64_t>(session._updateAt));
        if(sqlite3_step(stmt) != SQLITE_DONE)
        {
            ERR("Failed to insert session: {}", sqlite3_errmsg(_db));
            sqlite3_finalize(stmt);
            return false;
        }
        sqlite3_finalize(stmt);
        INF("Session inserted successfully: {}", session._sessionId);
        return true;
    }

    // 获取指定会话信息
    std::shared_ptr<Session> DataManager::getSession(const std::string& sessionId) const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if(!checkDb())
        {
            return nullptr;
        }
        std::string sql = R"(
            SELECT * FROM sessions WHERE session_id = ?;
        )";
        sqlite3_stmt* stmt = nullptr;
        if(sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK)
        {
            ERR("Failed to prepare statement: {}", sqlite3_errmsg(_db));
            return nullptr;
        }
        sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        if(sqlite3_step(stmt) != SQLITE_ROW)
        {
            DBG("Session not found: {}", sessionId);
            sqlite3_finalize(stmt);
            return nullptr;
        }
        std::shared_ptr<Session> session = std::make_shared<Session>();
        session->_sessionId = std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0)));
        session->_modelName = std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1)));
        session->_createAt = static_cast<time_t>(sqlite3_column_int64(stmt, 2));
        session->_updateAt = static_cast<time_t>(sqlite3_column_int64(stmt, 3));
        session->_messages = getMessagesUnlocked(sessionId);
        sqlite3_finalize(stmt);
        INF("Session fetched successfully: {}", sessionId);
        return session;
    }

    bool DataManager::updateSessionTimestampUnlocked(const std::string& sessionId)
    {
        std::string sql = R"(
            UPDATE sessions SET update_at = ? WHERE session_id = ?;
        )";
        sqlite3_stmt* stmt = nullptr;
        if(sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK)
        {
            ERR("Failed to prepare statement: {}", sqlite3_errmsg(_db));
            return false;
        }
        sqlite3_bind_int64(stmt, 1, static_cast<int64_t>(std::time(nullptr)));
        sqlite3_bind_text(stmt, 2, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        if(sqlite3_step(stmt) != SQLITE_DONE)
        {
            ERR("Failed to update session timestamp: {}", sessionId);
            sqlite3_finalize(stmt);
            return false;
        }
        sqlite3_finalize(stmt);
        INF("Session timestamp updated successfully: {}", sessionId);
        return true;
    }

    // 更新指定会话时间戳
    bool DataManager::updateSessionTimestamp(const std::string& sessionId)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if(!checkDb())
        {
            return false;
        }
        return updateSessionTimestampUnlocked(sessionId);
    }

    // 删除指定会话
    bool DataManager::deleteSession(const std::string& sessionId)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if(!checkDb())
        {
            return false;
        }
        std::string sql = R"(
            DELETE FROM sessions WHERE session_id = ?;
        )";
        sqlite3_stmt* stmt = nullptr;
        if(sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK)
        {
            ERR("Failed to prepare statement: {}", sqlite3_errmsg(_db));
            return false;
        }
        sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        if(sqlite3_step(stmt) != SQLITE_DONE)
        {
            ERR("Failed to delete session: {}", sessionId);
            sqlite3_finalize(stmt);
            return false;
        }
        sqlite3_finalize(stmt);
        INF("Session deleted successfully: {}", sessionId);
        return true;
    }

    // 获取所有会话ID
    std::vector<std::string> DataManager::getAllSessionIds() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if(!checkDb())
        {
            return {};
        }
        std::string sql = R"(
            SELECT session_id FROM sessions;
        )";
        sqlite3_stmt* stmt = nullptr;
        if(sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK)
        {
            ERR("Failed to prepare statement: {}", sqlite3_errmsg(_db));
            return std::vector<std::string>();
        }
        std::vector<std::string> sessionIds;
        while(sqlite3_step(stmt) == SQLITE_ROW)
        {
            sessionIds.push_back(std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))));
        }
        sqlite3_finalize(stmt);
        return sessionIds;
    }

    // 获取所有会话
    std::vector<std::shared_ptr<Session>> DataManager::getAllSessions() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if(!checkDb())
        {
            return {};
        }
        std::string sql = R"(
            SELECT * FROM sessions;
        )";
        sqlite3_stmt* stmt = nullptr;
        if(sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK)
        {
            ERR("Failed to prepare statement: {}", sqlite3_errmsg(_db));
            return std::vector<std::shared_ptr<Session>>();
        }
        std::vector<std::shared_ptr<Session>> sessions;
        while(sqlite3_step(stmt) == SQLITE_ROW)
        {
            std::shared_ptr<Session> session = std::make_shared<Session>();
            session->_sessionId = std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0)));
            session->_modelName = std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1)));
            session->_createAt = static_cast<time_t>(sqlite3_column_int64(stmt, 2));
            session->_updateAt = static_cast<time_t>(sqlite3_column_int64(stmt, 3));
            session->_messages = getMessagesUnlocked(session->_sessionId);
            sessions.push_back(session);
        }
        sqlite3_finalize(stmt);
        return sessions;
    }

    // 获取会话数量
    int64_t DataManager::getSessionCount() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if(!checkDb())
        {
            return 0;
        }
        std::string sql = R"(
            SELECT COUNT(*) FROM sessions;
        )";
        sqlite3_stmt* stmt = nullptr;
        if(sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK)
        {
            ERR("Failed to prepare statement: {}", sqlite3_errmsg(_db));
            return 0;
        }
        if(sqlite3_step(stmt) != SQLITE_ROW)
        {
            ERR("Failed to get session count: {}", sqlite3_errmsg(_db));
            sqlite3_finalize(stmt);
            return 0;
        }
        int64_t count = sqlite3_column_int64(stmt, 0);
        sqlite3_finalize(stmt);
        return count;
    }

    // 插入新消息 (插入消息时, 会更新会话的修改时间戳)
    bool DataManager::insertMessage(const std::string& sessionId, const Message& message)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if(!checkDb())
        {
            return false;
        }
        if(message._messageId.empty())
        {
            ERR("Message id is empty, sessionId: {}", sessionId);
            return false;
        }
        std::string sql = R"(
            INSERT INTO messages (message_id, session_id, role, content, timestamp)
            VALUES (?, ?, ?, ?, ?);
        )";
        sqlite3_stmt* stmt = nullptr;
        if(sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK)
        {
            ERR("Failed to prepare statement: {}", sqlite3_errmsg(_db));
            return false;
        }
        sqlite3_bind_text(stmt, 1, message._messageId.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, message._role.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, message._content.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 5, static_cast<int64_t>(message._timestamp));
        if(sqlite3_step(stmt) != SQLITE_DONE)
        {
            ERR("Failed to insert message: {}", sessionId);
            sqlite3_finalize(stmt);
            return false;
        }
        sqlite3_finalize(stmt);
        INF("Message inserted successfully: {}", sessionId);
        return updateSessionTimestampUnlocked(sessionId);
    }

    std::vector<Message> DataManager::getMessagesUnlocked(const std::string& sessionId) const
    {
        std::string sql = R"(
            SELECT message_id, role, content, timestamp FROM messages WHERE session_id = ?;
        )";
        sqlite3_stmt* stmt = nullptr;
        if(sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK)
        {
            ERR("Failed to prepare statement: {}", sqlite3_errmsg(_db));
            return {};
        }
        sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        std::vector<Message> messages;
        while(sqlite3_step(stmt) == SQLITE_ROW)
        {
            Message message;
            message._messageId = std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0)));
            message._role = std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1)));
            message._content = std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2)));
            message._timestamp = static_cast<time_t>(sqlite3_column_int64(stmt, 3));
            messages.push_back(message);
        }
        sqlite3_finalize(stmt);
        return messages;
    }

    // 获取指定会话历史消息
    std::vector<Message> DataManager::getMessages(const std::string& sessionId) const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if(!checkDb())
        {
            return {};
        }
        return getMessagesUnlocked(sessionId);
    }

    // 删除指定会话的所有消息
    bool DataManager::deleteSessionMessages(const std::string& sessionId)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if(!checkDb())
        {
            return false;
        }
        std::string sql = R"(
            DELETE FROM messages WHERE session_id = ?;
        )";
        sqlite3_stmt* stmt = nullptr;
        if(sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK)
        {
            ERR("Failed to prepare statement: {}", sqlite3_errmsg(_db));
            return false;
        }
        sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        if(sqlite3_step(stmt) != SQLITE_DONE)
        {
            ERR("Failed to delete session messages: {}", sessionId);
            sqlite3_finalize(stmt);
            return false;
        }
        sqlite3_finalize(stmt);
        INF("Session messages deleted successfully: {}", sessionId);
        return true;
    }
}