#include "AIRequest.h"
#include <QDebug>
#include <QtConcurrent/QtConcurrent> 
AiRequester::AiRequester(QObject* parent)
    : QObject(parent)
{
    moveToThread(&m_worker);
    connect(&m_worker, &QThread::started, this, &AiRequester::WorkerLoop);
    this->m_jsonTemplate = nlohmann::json({
        {"model", "gpt-3.5-turbo"},
        {"messages", nlohmann::json::array({
            nlohmann::json({
                {"role", "system"},
                {"content", "You are a helpful assistant."}
            })
        })}, // 此位置修正了以匹配正确的 JSON 数组
        {"max_tokens", 1000},
        {"n", 1},
        {"stream", false},
        {"api_key", ""},
        {"url", ""}
        });
}

AiRequester::~AiRequester()
{
    m_mtx.lock();
    m_quit = true;
    m_wait.wakeOne();
    m_mtx.unlock();
    m_worker.quit();
    m_worker.wait();
}

void AiRequester::Start()
{
    if (!m_worker.isRunning())
    {
        m_worker.start();
    }
    emit requesterRunning(m_worker.isRunning());
}

void AiRequester::AppendRequest(const JsonPacket& pkt)
{
    QMutexLocker l(&m_mtx);
	m_queue.enqueue(pkt);
	m_wait.wakeOne();
}

void AiRequester::SetJsonTemplate(QJsonObject& jsonObj)
{
    this->bInitStatus_UserTemplate = true;
    bool ok = _SetJsonTemplate(jsonObj);
    emit initAIStatus(GetInitAIStatus(), ok);
    return;
}

void AiRequester::SetJsonTemplate_DefaultJson(QJsonObject& jsonObj)
{
    this->bInitStatus_UseDefault = true;
    bool ok = _SetJsonTemplate(jsonObj);
    emit initAIStatus(GetInitAIStatus(), ok);
    return;
}

void AiRequester::SetWaitTime(int ms)
{
    this->AI_TIMEOUT_MS = ms;
    return;
}

void AiRequester::WorkerLoop()
{
    forever
    {
        m_mtx.lock();
        while (!m_quit && m_queue.isEmpty())
            m_wait.wait(&m_mtx);
        if (m_quit) 
        {
            m_mtx.unlock(); 
            break; 
        }
        JsonPacket req = m_queue.dequeue();
        m_mtx.unlock();

        emit templateStatusID(GetInitAIStatus());
        bool isTestMsg = req.json["type"].toString().compare(TEST_REQUEST_AI) == 0;
        bool hasBody = req.json.contains("message_body");
        if (isTestMsg == true || hasBody == false) // 测试包或无消息体
        {
            req.json["return_msg"] = "Ciallo～ (∠・ω< )⌒★";
            req.json["template_value"] = GetInitAIStatus();
            
        }
        else    // 正常提问
        {
            QString reply = DoRequest(req.json["message_body"].toString());
            req.json["return_msg"] = reply;
            req.json.insert("template_value", QJsonValue(GetInitAIStatus()));
        }
        
        emit replyPkt(req);   // 返回结果
    }
}

QString AiRequester::DoRequest(const QString& req)
{
    if (!this->bInitTemplate)
    {
        return QString("AI Manager initialization failed");
    }

    // 在主线程构造用于异步的纯 std::string 副本（避免在子线程使用 Qt 类型）
    std::string jsonTemplateStr = m_jsonTemplate.dump();
    std::string reqStd = req.toStdString();

    // 把阻塞调用放到 std::async 线程池。值捕获并移动大字符串，保证 lambda 内部独立且线程安全
    std::future<std::string> fu = std::async(std::launch::async, [jsonTemplateStr = std::move(jsonTemplateStr), reqStd = std::move(reqStd)]() -> std::string {
            try {
                auto reqJson = nlohmann::json::parse(jsonTemplateStr);
                if (!reqJson.contains("messages"))
                    return std::string();
                reqJson["messages"].push_back(
                    { {"role", "user"}, {"content", reqStd} });

                return AIManager::instance().GetAIReply(reqJson);
            }
            catch (const std::exception& e) {
                // 捕获 json 解析或 AIManager 内部异常，避免异常穿透导致 terminate
                return std::string();
            }
        });

    // 等待指定时长
    if (fu.wait_for(std::chrono::milliseconds(AI_TIMEOUT_MS)) == std::future_status::timeout)
    {
        return QString();  // 超时返回空串
    }

    try {
        std::string result = fu.get(); // 取结果
        return QString::fromStdString(result);
    }
    catch (const std::exception& e) {
        // 发生异常，返回空或记录
        return QString();
    }
}


QString AiRequester::DoRequest_History(const nlohmann::json::array_t& req)
{
    if (!this->bInitTemplate)
    {
        return QString("AI Manager initialization failed");
    }
    // 把阻塞调用放到 std::async 线程池
    std::future<std::string> fu = std::async(std::launch::async, [this, req]() {
        // 调用 AIManager
        nlohmann::json reqJson = m_jsonTemplate;
        if (reqJson.contains("messages") == false)
        {
            return std::string("");
        }
        for(int i = 0; i < req.size(); i++)
		{
            
			reqJson["messages"].push_back(req.at(i));
		}
        return AIManager::instance().GetAIReply(reqJson);
        });

    // 等待指定时长
    if (fu.wait_for(std::chrono::milliseconds(AI_TIMEOUT_MS)) == std::future_status::timeout)
    {
        return QString();          // 超时返回空串
    }
    return QString::fromStdString(fu.get());
}

int AiRequester::GetInitAIStatus()
{
    unsigned char uc_status = 0;
    if (this->bInitStatus_UseDefault)
    {
        uc_status |= 1;
    }
    if (this->bInitStatus_UserTemplate)
    {
        uc_status |= (1 << 1);
    }
    return static_cast<int>(uc_status);
}

bool AiRequester::_SetJsonTemplate(QJsonObject& jsonObj)
{
    if (bInitTemplate)
        return true;
    QString qstr = QJsonDocument(jsonObj).toJson(QJsonDocument::Compact);
    std::string stdstr = qstr.toUtf8().toStdString();

    try
    {
        this->m_jsonTemplate = nlohmann::json::parse(stdstr);  // 或 _json.dump()
    }
    catch (const nlohmann::json::exception& e)
    {
        emit errorTemplate();
        return false;
    }
    std::string url, api_key;
    if (this->m_jsonTemplate.contains("url"))
    {
        url = this->m_jsonTemplate["url"].get<std::string>();
    }
    else
    {
        emit errorURL();
        return false;
    }
    if (this->m_jsonTemplate.contains("api_key"))
    {
        api_key = this->m_jsonTemplate["api_key"].get<std::string>();
    }
    else
    {
        emit errorAPI_KEY();
        return false;
    }
    emit templateURL(url);
    emit templateAPI_Key(api_key);
    bool bInitStatus = AIManager::instance().InitAIManager(url, api_key);
    this->bInitTemplate = true;
    return bInitStatus;
}

void AiRequester::AddRequest(const JsonPacket& pkt)
{
    QMutexLocker l(&m_mtx);
    m_queue.enqueue(pkt);
    m_wait.wakeOne();
}
