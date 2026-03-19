#pragma once
#include "PublicDataStruct.h"
#include "nlohmann/json.hpp"
#include "AIManager.h"

#include <QObject>
#include <QString>
#include <QQueue>
#include <QMutex>
#include <QWaitCondition>
#include <QThread>
#include <QJsonDocument>
#include <QFuture>
#include <QFutureWatcher>
#include <future>
#include <chrono>

class AiRequester : public QObject
{
    Q_OBJECT
public:
    explicit AiRequester(QObject* parent = nullptr);
    ~AiRequester();
    // 开始函数
    void Start();
    // 添加请求
    void AppendRequest(const JsonPacket& pkt);
    // 设置json模板 - 接口
    void SetJsonTemplate(QJsonObject& jsonObj);
    // 设置Json模板 使用内置Json - 接口
    void SetJsonTemplate_DefaultJson(QJsonObject& jsonObj);
    // 设置超时时间
    void SetWaitTime(int ms);
private:
    // 后台线程主循环
    void WorkerLoop();      
    // 阻塞 - AI调用
    QString DoRequest(const QString& req); // 阻塞 - AI调用
    // 阻塞 - AI调用 - 使用历史记录版本
    QString DoRequest_History(const nlohmann::json::array_t& req);
    // 获取初始化状态
    int GetInitAIStatus();
    // 设置json模板 - 实现
    bool _SetJsonTemplate(QJsonObject& jsonObj);
private slots:
    // 任意线程调，非阻塞
    void AddRequest(const JsonPacket& pkt);

private:
    nlohmann::json m_jsonTemplate;
    QThread m_worker;
    QQueue<JsonPacket> m_queue;
    QMutex m_mtx;
    QWaitCondition m_wait;
    bool m_quit = false;

    int AI_TIMEOUT_MS = 15000;  // 10s
    bool isSetJsonTemplate = false;
    bool bInitStatus_UseDefault = false;
    bool bInitStatus_UserTemplate = false;
    bool bInitTemplate = false;
signals:
    // 每完成一个请求就抛一次，参数是原始消息+结果
    void replyPkt(const JsonPacket& pkt);
    void replyReady(JsonPacket& pkt, const QString& reply);
    void requesterRunning(bool running);
    // error
    void errorTemplate();
    void errorURL();
    void errorAPI_KEY();
    void getJsonTemplate(); 
    void templateURL(std::string url);
    void templateAPI_Key(std::string api_key);
    void templateStatusID(int statusID);
    void initAIStatus(int statusID, bool init);
};