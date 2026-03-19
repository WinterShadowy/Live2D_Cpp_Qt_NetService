#pragma once

#include <QJsonObject>
#include <QTcpSocket>
#include <QQueue>
#include <QMutex>
#include <QWaitCondition>

typedef struct JSONPACKET
{
    qint64  replyId;      // 由服务器生成，回包原样带回
    QJsonObject json;
    QTcpSocket* sender;   // 记录来源连接
}JsonPacket;

template<typename T>
class ObjectPool {
public:
    T* take() 
    { 
        return m_pool.isEmpty() ? new T : m_pool.dequeue(); 
    }
    void give(T* t) 
    { 
        m_pool.enqueue(t); 
    }
private:
    QQueue<T*> m_pool;
};


// 消息类型
// AI请求
#define REQUEST_AI              "request_AI"
// 测试AI请求
#define TEST_REQUEST_AI         "test_request_AI"
// 在模型窗口上显示消息
#define SHOW_MSG                "show_msg"
// 测试在模型窗口上显示消息
#define TEST_SHOW_MSG           "test_show_msg"
// 获取进程信息
#define GET_PROCESS_INFO        "get_process_info"
// 获取服务器信息
#define GET_SERVER_INFO         "get_server_info"
// 获取账号信息
#define GET_ACCOUNT_INFO        "get_account_info"
// 获取json模板
#define GET_JSON_TEMPLATE       "get_json_template"
// 这些消息不需要返回
#define RETURN_MSG              "return_msg"
// 初始化AI模块后的消息
#define INIT_AI_MSG             "init_ai_msg"