#include "ChildNetClient.h"


#include <QApplication>
#include <QHostAddress>
#include <QTcpSocket>
#include <QMessageBox>
#include <QVBoxLayout>
#include <QTime>

/*----------------  ChildNetClient  ----------------*/
ChildNetClient& ChildNetClient::instance()
{
    static ChildNetClient ins;
    return ins;
}

void ChildNetClient::Start()
{  
    StartDispatcherServer(this->m_port_plugin);
    StartAIServer();
    StartModelTCPServer_V_4(this->m_port_model);
}

void ChildNetClient::Stop()
{
    // 安全关闭 socket
    if (m_socket)
    {
        // 断开所有信号（线程安全）
        QMetaObject::invokeMethod(m_socket, [this]() {
            m_socket->disconnect();  // 断开所有信号
            if (m_socket->isOpen())
                m_socket->close();
            m_socket->deleteLater();
            }, Qt::QueuedConnection);

        m_socket = nullptr;
    }

    // 停止发送线程
    if (m_sendThreadObj)
    {
        m_sendThreadObj->requestInterruption();
        m_sendThreadObj->quit();
        m_sendThreadObj->wait(3000);
        delete m_sendThreadObj;
        m_sendThreadObj = nullptr;
    }

    // 停止首包线程
    if (m_recvThreadObj)  // 首包和持续接收共用一个线程
    {
        m_recvThreadObj->requestInterruption();
        m_recvThreadObj->quit();
        m_recvThreadObj->wait(3000);
        delete m_recvThreadObj;
        m_recvThreadObj = nullptr;
    }

    // 删除 worker 对象
    // 不要手动 delete，避免重复释放
    m_sendWorker = nullptr;
    m_firstRecvWorker = nullptr;
    m_recvWorker = nullptr;

    // 清理调度器
    if (m_dispatcher)
    {
        m_dispatcher->Stop();
        delete m_dispatcher;
        m_dispatcher = nullptr;
    }
    if (m_requester)
    {
        delete m_requester;
        m_requester = nullptr;
    }
}

void ChildNetClient::_SendMessage(const JsonPacket& pkt)
{
    QJsonDocument doc(pkt.json);
    if (doc.toJson(QJsonDocument::Compact).size() > 100000)
        return;
    m_sendQueue.enqueue(pkt);
}

void ChildNetClient::_SendMessage(const QJsonObject& obj)
{
    JsonPacket pkt;
	pkt.json = obj;
    pkt.replyId = 0;
    pkt.sender = nullptr;
	m_sendQueue.enqueue(pkt);
    return;
}

bool ChildNetClient::GuiEnabled() const
{
    return m_enableGui;
}

void ChildNetClient::SetGuiEnabled(bool v)
{
    m_enableGui = v;
    return;
}

void ChildNetClient::SetPluginPort(quint16 port)
{
    m_port_plugin = port;
    return;
}

void ChildNetClient::SetModelPort(quint16 port)
{
    m_port_model = port;
    return;
}

void ChildNetClient::CreateGui()
{
    if (!m_enableGui || m_window)
        return;

    m_window = new QWidget;
    m_window->setWindowTitle("调试窗口");

    m_tabWidget = new QTabWidget();
	m_tabWidget->setObjectName(QString::fromUtf8("tabWidget"));

    // 模型进程与本进程相关
    QWidget* tab_model = CreateModelGUI();
    QWidget* tab_plugin = CreatePluginGUI();
    QWidget* tab_aiserver = CreateAIGUI();
    m_tabWidget->addTab(tab_model, "模型进程");
	m_tabWidget->addTab(tab_plugin, "插件进程");
	m_tabWidget->addTab(tab_aiserver, "AI进程");
    
    QVBoxLayout* vlayout = new QVBoxLayout(m_window);
	vlayout->addWidget(m_tabWidget);

    m_window->resize(800, 600);
    m_window->show();
}

ChildNetClient::ChildNetClient(QObject* parent) : QObject(parent)
{
    qRegisterMetaType<QJsonObject>("QJsonObject");
    qRegisterMetaType<JsonPacket>("JsonPacket&");
    this->jsonTemplate = QJsonObject{
        {"model", "gpt-3.5-turbo"},
        {"messages", QJsonArray{
            QJsonObject{{"role", "system"}, {"content", "你是一只猫娘"}}
            }},
        {"max_tokens", 1000},
        {"n", 1},
        {"stream", false},
        {"api_key", ""},
        {"url", ""}
    };
    // 收到首包后初始化
    this->m_dispatcher = new JsonDispatcher();
    this->m_requester = new AiRequester();
}

ChildNetClient::~ChildNetClient()
{
    Stop();
}

bool ChildNetClient::CheckTemplate(QJsonObject jsonObj)
{
    if (!jsonObj.contains("type"))
    {
        return false;
    }
    QString type = jsonObj["type"].toString();
    if (type.compare("template") == 0 && jsonObj.contains("body"))
    {
        QJsonValue bodyValue = jsonObj["body"];
        // 检查 "body" 是否为对象或数组，并且不为空
        if (bodyValue.isObject() && (bodyValue.toObject().isEmpty() == false))
        {
            this->jsonTemplate = bodyValue.toObject();
            return true;
        }
    }
    return false;
}

bool ChildNetClient::CheckTemplate()
{
    if (m_label_status)
    {
        QString text = QString("收到首包");
        m_label_status->setText(text);
    }
    m_recvQueue.clear();

    if (CheckTemplate(jsonTemplate) == false)
    {
        // 回送错误消息
        _SendMessage(QJsonObject({
            {"type","return_msg"},
            {"messsage_body", false},
            {"attribute", 0}
        }));
        return false;
    }
    // 回送就绪消息
    
    _SendMessage(QJsonObject({ 
        {"type","return_msg"},
        {"message_body", true}
    }));
    return true;
}

void ChildNetClient::StartModelTCPServer_V_3(quint16 port)
{
    // 建立连接
    QTcpSocket* sock = new QTcpSocket;
    sock->connectToHost(QHostAddress::LocalHost, port);
    if (!sock->waitForConnected(2500))
    {
        if (m_label_status)
            m_label_status->setText("无法连接到父进程");
       // sock->deleteLater();
    }

    // 创建线程对象
    m_sendThreadObj = new QThread(this);
    m_recvThreadObj = new QThread(this);
    m_firstThreadObj = new QThread(this);   // 专门跑首包

    // 创建发送工作对象并移动到发送线程
    m_sendWorker = new SendThread(sock, &m_sendQueue);
    m_sendWorker->moveToThread(m_sendThreadObj);

    // 创建首包工作对象并移动到首包线程
    m_firstRecvWorker = new FirstRecv(sock);
    m_firstRecvWorker->moveToThread(m_firstThreadObj);

    // 把 socket 也移动到 firstThreadObj
    // 保证 FirstRecv::run() 中对 socket 的阻塞调用在 socket 所在线程执行
    sock->moveToThread(m_firstThreadObj);

    // 首包接收成功的处理：保存模板、校验、启动持续接收
    connect(m_firstRecvWorker, &FirstRecv::firstJsonOk, this, [this, sock](const QJsonObject& json) {
        // 保存模板并检查
        this->jsonTemplate = json;
        if (!CheckTemplate()) 
        {
            emit jsonTemplateError();
            // 让首包线程退出
            if (m_firstThreadObj && m_firstThreadObj->isRunning()) 
            {
                QMetaObject::invokeMethod(m_firstThreadObj, "quit", Qt::QueuedConnection);
            }
            return;
        }
        
        this->m_requester->SetJsonTemplate(this->jsonTemplate);
        if (this->m_plaintextEdit_queueInfo)
        {
            QString pktTxt = QString("首包Json信息:%1")
                .arg(QJsonDocument(jsonTemplate).toJson(QJsonDocument::Compact));
            m_plaintextEdit_output->appendPlainText(pktTxt);
        }
        // 首包成功：退出首包线程的事件循环,FirstRecv::run 应自行返回
        if (m_firstThreadObj && m_firstThreadObj->isRunning())
        {
            QMetaObject::invokeMethod(m_firstThreadObj, "quit", Qt::QueuedConnection);
        }
        // 启动持续接收线程（如果尚未启动），并把 socket 移到该线程
        if (!m_recvThreadObj->isRunning())
        {
            m_recvThreadObj->start();
        }
        // 把 socket 移动到持续接收线程
        sock->moveToThread(m_recvThreadObj);
        // 在持续接收线程中创建 worker（保证在主线程创建并 moveToThread）
        // 注意：这里在信号处理上下文（主线程）执行，安全创建并移动
        m_recvWorker = new ContinousRecv(sock, &m_recvQueue);
        m_recvWorker->moveToThread(m_recvThreadObj);
        emit jsonTemplateOK();  // 标记模板 OK
        // 把 readyRead 连到持续接收（QueuedConnection 保证槽在 m_recvWorker 所在线程执行）
        sock->disconnect(SIGNAL(readyRead()));
        connect(sock, &QTcpSocket::readyRead, m_recvWorker, &ContinousRecv::recvNext, Qt::QueuedConnection);
        // 持续接收的信号接回主类
        connect(m_recvWorker, &ContinousRecv::recvJson, this, &ChildNetClient::ClassificationRecvPkt, Qt::QueuedConnection);
        }, Qt::QueuedConnection);
    // 模板校验成功
    connect(this, &ChildNetClient::jsonTemplateOK, this, [this, sock]() {
       
        }, Qt::QueuedConnection);
    // 模板校验失败
    connect(this, &ChildNetClient::jsonTemplateError, this, [this, sock]() {
        this->m_requester->SetJsonTemplate_DefaultJson(jsonTemplate);
        }, Qt::QueuedConnection);

    // 首包超时处理（在主线程更新 UI 并退出）
    connect(m_firstRecvWorker, &FirstRecv::firstJsonTimeout, this, [this, sock]() {
        if (m_label_status)
            m_label_status->setText("首包超时");
        if (this->m_plaintextEdit_queueInfo)
        {
            QString pktTxt = QString("超时默认Json信息:%1")
                .arg(QJsonDocument(jsonTemplate).toJson(QJsonDocument::Compact));
            m_plaintextEdit_output->appendPlainText(pktTxt);
        }
        this->m_requester->SetJsonTemplate_DefaultJson(jsonTemplate);
        if (sock) 
        {
            sock->disconnect();
            sock->close();
        }
        QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection);
        }, Qt::QueuedConnection);

    // 发送线程 -> 接收线程 的转发（如果 m_recvWorker 还未创建，lambda 会在调用时检查）
    connect(m_sendWorker, &SendThread::transmitJsonPacketToRecvThread, this, [this](const JsonPacket& pkt) {
        if (m_recvWorker)
            m_recvWorker->SetPktBuffer(pkt);
        }, Qt::QueuedConnection);

    // 启动线程入口：发送线程 start -> run()
    connect(m_sendThreadObj, &QThread::started, m_sendWorker, &SendThread::run);
    // 启动首包线程入口：firstThread started -> firstRecv run
  

    // GUI 辅助：当启用 GUI 时，把首包超时也写到 GUI（QueuedConnection）
    if (this->m_enableGui) 
    {
        connect(sock, &QTcpSocket::readyRead, this, [this]() {
            m_plaintextEdit_queueInfo->appendPlainText("收到接收父进程消息");
            });
        connect(m_sendWorker, &SendThread::transmitJsonPacketToRecvThread, this, [this](const JsonPacket& pkt) {
            QString text = QString("转发包！ID：%1")
                .arg(pkt.replyId);
            m_plaintextEdit_queueInfo->appendPlainText(text);
            });
        connect(m_recvWorker, &ContinousRecv::recvJson, this, [this](const JsonPacket& pkt) {
            QString text = QString("count:%1 | recvQ:%2 | sendQ:%3")
                .arg(m_count)
                .arg(m_recvQueue.size())
                .arg(m_sendQueue.size());
            m_plaintextEdit_queueInfo->appendPlainText(text);

            QString pktTxt = QString("ID:%1  Json:%2")
                .arg(pkt.replyId)
                .arg(QJsonDocument(pkt.json).toJson(QJsonDocument::Compact));
            m_plaintextEdit_output->appendPlainText(pktTxt);
            ++m_count;
            }, Qt::QueuedConnection);
        connect(m_firstRecvWorker, &FirstRecv::firstJsonTimeout, this, [this]() {
            m_plaintextEdit_queueInfo->appendPlainText("首包超时");
            }, Qt::QueuedConnection);     
    }

    // 启动发送线程与首包线程，先发送线程，再首包线程
    m_sendThreadObj->start();
    m_firstThreadObj->start();
}

void ChildNetClient::StartModelTCPServer_V_4(quint16 port)
{
    QTcpSocket* sock = new QTcpSocket;
    this->m_socket = sock;

    sock->connectToHost(QHostAddress::LocalHost, port);
    if (!sock->waitForConnected(2500))
    {
        if (m_label_status)
            m_label_status->setText("无法连接到父进程");
        sock->deleteLater();
        m_socket = nullptr;

        // 连接父进程失败： 退出
		// timeout： 2.5s 后自动触发，确保不会因为父进程未启动而一直卡在这里
		QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection);
        return;
    }

    this->m_sendThreadObj = new QThread(this);
    this->m_recvThreadObj = new QThread(this);

    sock->moveToThread(this->m_recvThreadObj);

    this->m_sendWorker = new SendThread(sock, &m_sendQueue);
    this->m_sendWorker->moveToThread(this->m_sendThreadObj);

    this->m_firstRecvWorker = new FirstRecv(sock);
    this->m_firstRecvWorker->moveToThread(this->m_recvThreadObj);
    connect(this->m_recvThreadObj, &QThread::started, m_firstRecvWorker, &FirstRecv::start, Qt::QueuedConnection);

	// 首包接收成功的处理：保存模板、校验、启动持续接收
    connect(m_firstRecvWorker, &FirstRecv::firstJsonOk, this, [this, sock](const QJsonObject& json) {
        this->jsonTemplate = json;
        if (!CheckTemplate())
        {
            emit jsonTemplateError();
            return;
        }
        this->m_requester->SetJsonTemplate(this->jsonTemplate);

		// 启动持续接收线程（如果尚未启动），并把 socket 移到该线程
        if (!m_recvWorker)
        {
            m_recvWorker = new ContinousRecv(sock, &m_recvQueue);
            m_recvWorker->moveToThread(m_recvThreadObj);
            connect(sock, &QTcpSocket::readyRead, m_recvWorker, &ContinousRecv::recvNext, Qt::QueuedConnection);
            // 连接持续接收线程的信号
            connect(m_recvWorker, &ContinousRecv::sendFrontPak, this, [this](QJsonObject jsonObj) {
                JsonPacket pkt = this->m_recvQueue.takefront();
                pkt.json = jsonObj;
                this->m_dispatcher->SubmitToSend(pkt);
            }, Qt::QueuedConnection);

			// GUI 辅助：显示接收包的 Json 信息（QueuedConnection）
            if (m_enableGui)
            {
                connect(m_recvWorker, &ContinousRecv::sendFrontPak, this, [this](QJsonObject jsonObj) {
                    JsonPacket pkt = this->m_recvQueue.takefront();
                    pkt.json = jsonObj;
                    QString text = QString("接受包：count:%1 | recvQ:%2 | sendQ:%3")
                        .arg(m_count)
                        .arg(m_recvQueue.size())
                        .arg(m_sendQueue.size());
                    m_plaintextEdit_queueInfo->appendPlainText(text);

                    QString pktTxt = QString("ID:%1  Json:%2  sender:%3")
                        .arg(pkt.replyId)
                        .arg(QJsonDocument(pkt.json).toJson(QJsonDocument::Compact))
                        .arg(pkt.sender == nullptr ? "null" : pkt.sender->objectName());
                    m_plaintextEdit_output->appendPlainText(pktTxt);
                    ++m_count;
                    });
            }
        }

        if (m_plaintextEdit_output)
        {
            QString pktTxt = QString("首包Json信息:%1").arg(QJsonDocument(jsonTemplate).toJson(QJsonDocument::Compact));
            m_plaintextEdit_output->appendPlainText(pktTxt);
        }
        emit jsonTemplateOK();
    }, Qt::QueuedConnection);

    // 首包接收超时的处理
    connect(m_firstRecvWorker, &FirstRecv::firstJsonTimeout, this, [this, sock]() {
        if (m_label_status)
            m_label_status->setText("首包超时");
        if (m_plaintextEdit_output)
        {
            QString pktTxt = QString("超时默认Json信息:%1").arg(QJsonDocument(jsonTemplate).toJson(QJsonDocument::Compact));
            m_plaintextEdit_output->appendPlainText(pktTxt);
        }
        this->m_requester->SetJsonTemplate_DefaultJson(jsonTemplate);
        if (sock)
            QMetaObject::invokeMethod(sock, "close", Qt::QueuedConnection);
        QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection);
    }, Qt::QueuedConnection);

    // 连接持续接收线程的信号
    connect(m_sendWorker, &SendThread::transmitJsonPacketToRecvThread, this, &ChildNetClient::EnqueueRecv, Qt::QueuedConnection);
    if (m_enableGui)
    {
        connect(sock, &QTcpSocket::readyRead, this, [this]() {
            m_plaintextEdit_queueInfo->appendPlainText("收到接收父进程消息");
            }, Qt::QueuedConnection);

        connect(m_sendWorker, &SendThread::transmitJsonPacketToRecvThread, this, [this](const JsonPacket& pkt) {
            QString text = QString("转发包！ID：%1").arg(pkt.replyId);
            m_plaintextEdit_queueInfo->appendPlainText(text);
            QString pktTxt = QString("ID:%1  Json:%2  sender:%3")
                .arg(pkt.replyId)
                .arg(QJsonDocument(pkt.json).toJson(QJsonDocument::Compact))
                .arg(pkt.sender == nullptr ? "null" : "有效sender");
            m_plaintextEdit_output->appendPlainText(pktTxt);
            }, Qt::QueuedConnection);

        connect(m_firstRecvWorker, &FirstRecv::firstJsonTimeout, this, [this]() {
            m_plaintextEdit_queueInfo->appendPlainText("首包超时");
            }, Qt::QueuedConnection);
    }

    m_recvThreadObj->start();
    connect(m_sendThreadObj, &QThread::started, m_sendWorker, &SendThread::run, Qt::QueuedConnection);
    m_sendThreadObj->start();
}

void  ChildNetClient::StartDispatcherServer(quint16 port)
{
    // 服务器启动成功就就启动分类机
    bool ok = m_dispatcher->Start(port);
    if (this->m_enableGui)
    {
        QString text = ok ? QString("插件服务启动成功") : QString("插件服务启动失败");
        this->m_plaintextEdit_plugin_prompt->appendPlainText(text);
    }
    // 连接相关信号
    connect(m_dispatcher, &JsonDispatcher::requestAI, this, [this](const JsonPacket& pkt) {
        this->m_requester->AppendRequest(pkt);
        }, Qt::QueuedConnection);
    connect(m_dispatcher, &JsonDispatcher::testRequestAI, this, [this](const JsonPacket& pkt) {
        JsonPacket pktBuffer = pkt;
        pktBuffer.replyId = 0;      // 客户端的测试包 replyId为0，需送回客户端
        this->m_requester->AppendRequest(pktBuffer);
        }, Qt::QueuedConnection);
    connect(m_dispatcher, &JsonDispatcher::showMsg, this, [this](const JsonPacket& pkt) {
        this->m_sendQueue.enqueue(pkt);
        }, Qt::QueuedConnection);
    connect(m_dispatcher, &JsonDispatcher::testShowMsg, this, [this](const JsonPacket& pkt) {
		JsonPacket pktBuffer = pkt;
		pktBuffer.replyId = 0;    // 客户端的测试包 replyId为0，需送回客户端
		this->m_sendQueue.enqueue(pktBuffer);
        }, Qt::QueuedConnection);
    connect(m_dispatcher, &JsonDispatcher::getProcessInfo, this, [this](const JsonPacket& pkt) {
        this->m_sendQueue.enqueue(pkt);
        }, Qt::QueuedConnection);
    if (this->m_enableGui)
    {
        // 调试窗口 - 插件服务  - 分类机
        connect(m_dispatcher, &JsonDispatcher::serverListenSuccess, this, [this, port]() {
            QString text = QString("插件服务启动成功，端口：%1")
                .arg(port);
            this->m_plaintextEdit_plugin_prompt->appendPlainText(text);
            });
        connect(m_dispatcher, &JsonDispatcher::serverListenFailed, this, [this]() {
            QString text = QString("插件服务启动失败");
            this->m_plaintextEdit_plugin_prompt->appendPlainText(text);
            });
        // 调试窗口 - 插件服务 - 客户端信息
        connect(m_dispatcher, &JsonDispatcher::packetInfo, this, [this](const JsonPacket& p) {
            QString text = QString("插件服务包：请求ID: %1 - JSON: %2")
                .arg(QString::number(p.replyId))
                .arg(QString(QJsonDocument(p.json).toJson(QJsonDocument::Compact)));
            this->m_plaintextEdit_plugin_msg->appendPlainText(text);
            }, Qt::QueuedConnection);

        // 调试窗口 - 插件服务 - 队列状态
        connect(m_dispatcher, &JsonDispatcher::queueSize, this, [this](int size) {
            QString text = QString("插件服务队列消息数：%1").arg(QString::number(size));
            this->m_plaintextEdit_plugin_prompt->appendPlainText(text);
            });
    }
}

void ChildNetClient::StartAIServer()
{
    // 处理回复的消息
    connect(m_requester, &AiRequester::replyPkt, this, &ChildNetClient::ClassificationAIReplyPKT, Qt::QueuedConnection);
    connect(m_requester, &AiRequester::initAIStatus, this, [this](int initStatusID, bool bInitStatus) {
        JsonPacket pktBuf;
        pktBuf.replyId = -1;
        pktBuf.json = QJsonObject({
            {"type",INIT_AI_MSG},
            {"message_body", "InitAIStatus"},
            {"init_id", initStatusID},
            {"init_status", bInitStatus},
            {"attribute", 0}
            });
        pktBuf.sender = nullptr;
        _SendMessage(pktBuf);
        });

	// GUI 辅助：显示 AI 请求器的状态与回复信息（QueuedConnection）
    if (m_enableGui)
    {
        connect(m_requester, &AiRequester::getJsonTemplate, this, [this]() {
            this->m_plaintextEdit_AI_status->appendPlainText("AI请求器：获取模板请求");
            }, Qt::QueuedConnection);
        connect(m_requester, &AiRequester::templateURL, this, [this](const std::string& url) {
            QString text = QString("AI请求器：Json模板URL:%1").arg(QString::fromStdString(url));
            this->m_plaintextEdit_AI_status->appendPlainText(text);
            });
        connect(m_requester, &AiRequester::templateAPI_Key, this, [this](const std::string& key) {
			QString text = QString("AI请求器：Json模板Key:%1").arg(QString::fromStdString(key));
			this->m_plaintextEdit_AI_status->appendPlainText(text);
            });
        connect(m_requester, &AiRequester::errorTemplate, this, [this]() {
            this->m_plaintextEdit_AI_status->appendPlainText("AI请求器：获取模板失败");
            });
        connect(m_requester, &AiRequester::errorURL, this, [this]() {
            this->m_plaintextEdit_AI_status->appendPlainText("AI请求器：获取模板URL失败");
            });
        connect(m_requester, &AiRequester::errorAPI_KEY, this, [this]() {
			this->m_plaintextEdit_AI_status->appendPlainText("AI请求器：获取模板Key失败");
            });
        connect(m_requester, &AiRequester::requesterRunning, this, [this](bool isRunning) {
            this->m_plaintextEdit_AI_status->appendPlainText(QString("AI请求器：%1").arg(isRunning ? "启动成功" : "启动失败"));
            });
        connect(m_requester, &AiRequester::replyPkt, this, [this](const JsonPacket& pkt) {
			QString text = QString("AI请求器：回复包：请求ID: %1 - JSON: %2")
				.arg(QString::number(pkt.replyId))
				.arg(QString(QJsonDocument(pkt.json).toJson(QJsonDocument::Compact)));
			this->m_plaintextEdit_AI_reply->appendPlainText(text);
            });
        connect(m_requester, &AiRequester::templateStatusID, this, [this](int value) {
			QString text = QString("AI请求器：模板状态ID：%1").arg(QString::number(value));
			this->m_plaintextEdit_AI_status->appendPlainText(text);
            }, Qt::QueuedConnection);
        connect(m_requester, &AiRequester::initAIStatus, this, [this](int initStatusID, bool bInitStatus) {
            QString text = QString("AI请求器：模板初始化状态：ID:%1 - 状态:%2")
                .arg(QString::number(initStatusID))
                .arg(bInitStatus ? "True" : "False");
            this->m_plaintextEdit_AI_status->appendPlainText(text);
            });
    }

	// 启动 AI 请求器
    this->m_requester->Start();
    return;
}

void ChildNetClient::EnqueueSend(const JsonPacket& pkt)
{
    this->m_sendQueue.enqueue(pkt);
    return;
}

void ChildNetClient::EnqueueRecv(const JsonPacket& pkt)
{
    this->m_recvQueue.enqueue(pkt);
    return;
}

QWidget* ChildNetClient::CreateModelGUI()
{
    QWidget* widget_model = new QWidget();

    m_label_status = new QLabel("提示");
    // 设置样式
    QString labelStyle = "QLabel {"
        "font-size: 14px;"  // 字体大小
        "font-weight: bold;" // 字体加粗
        "color: #333333;"    // 字体颜色
        "background-color: #f0f0f0;" // 背景颜色
        "border: 1px solid #cccccc;" // 边框
        "border-radius: 5px;" // 圆角
        "padding: 5px;"      // 内边距
        "margin: 5px;"       // 外边距
        "}";
    m_label_status->setStyleSheet(labelStyle);
    m_plaintextEdit_queueInfo = new QPlainTextEdit();
    QVBoxLayout* vLayout_server_status = new QVBoxLayout();
    vLayout_server_status->addWidget(m_label_status);
    vLayout_server_status->addWidget(m_plaintextEdit_queueInfo);

    // 父窗口 输入 & 输出
    m_label_input = new QLabel("输入");
    m_pushbutton_sendMessage = new QPushButton("发送显示消息");
    QHBoxLayout* hLayout_input = new QHBoxLayout();
    hLayout_input->addWidget(m_label_input);
    hLayout_input->addWidget(m_pushbutton_sendMessage);
    m_plaintextEdit_input = new QPlainTextEdit;
    QVBoxLayout* vLayout_input = new QVBoxLayout();
    vLayout_input->addLayout(hLayout_input);
    vLayout_input->addWidget(m_plaintextEdit_input);

    QHBoxLayout* hLayout_in_output = new QHBoxLayout();
    hLayout_in_output->addLayout(vLayout_server_status, 4);
    hLayout_in_output->addLayout(vLayout_input, 7);

    m_label_output = new QLabel("返回数据");
    m_plaintextEdit_output = new QPlainTextEdit;
    QVBoxLayout* vLayout_output = new QVBoxLayout();
    vLayout_output->addWidget(m_label_output);
    vLayout_output->addWidget(m_plaintextEdit_output);
    
    QVBoxLayout* vlayout_model = new QVBoxLayout(widget_model);
	vlayout_model->addLayout(hLayout_in_output);
	vlayout_model->addLayout(vLayout_output);

    connect(m_pushbutton_sendMessage, &QPushButton::clicked, this, [this]() {
        QString txt = m_plaintextEdit_input->toPlainText().trimmed();
        if (txt.isEmpty())
            return;
        QJsonObject obj;
        obj["type"] = SHOW_MSG;
        obj["message_body"] = txt;
        _SendMessage(obj);
        m_plaintextEdit_input->clear();
        });

    return widget_model;
}

QWidget* ChildNetClient::CreatePluginGUI()
{
    QWidget* widget_plugin = new QWidget();

    m_label_plugin_prompt = new QLabel("插件服务提示:");
    m_plaintextEdit_plugin_prompt = new QPlainTextEdit();
    QVBoxLayout* vLayout_plugin_status = new QVBoxLayout();
    vLayout_plugin_status->addWidget(this->m_label_plugin_prompt);
    vLayout_plugin_status->addWidget(this->m_plaintextEdit_plugin_prompt);

    m_label_plugin_msg_input = new QLabel("输入一个模拟消息");
    m_pushbutton_addPluginRequest = new QPushButton("模拟发送");
    QHBoxLayout* hlayout_msg = new QHBoxLayout();
    hlayout_msg->addWidget(m_label_plugin_msg_input);
    hlayout_msg->addWidget(m_pushbutton_addPluginRequest);
    m_plaintextEdit_plugin_input = new QPlainTextEdit();
    QVBoxLayout* vlayout_input = new QVBoxLayout();
    vlayout_input->addLayout(hlayout_msg);
    vlayout_input->addWidget(m_plaintextEdit_plugin_input);

    QHBoxLayout* hlayout_plugin_prompt = new QHBoxLayout();
    hlayout_plugin_prompt->addLayout(vLayout_plugin_status);
    hlayout_plugin_prompt->addLayout(vlayout_input);

    m_label_plugin_msg = new QLabel("收到的消息");
    m_plaintextEdit_plugin_msg = new QPlainTextEdit();
    QVBoxLayout* vlayout_msg = new QVBoxLayout();
    vlayout_msg->addWidget(m_label_plugin_msg);
    vlayout_msg->addWidget(m_plaintextEdit_plugin_msg);

    QVBoxLayout* vlayout_plugin = new QVBoxLayout(widget_plugin);
    vlayout_plugin->addLayout(hlayout_plugin_prompt);
    vlayout_plugin->addLayout(vlayout_msg);
    return widget_plugin;
}

QWidget* ChildNetClient::CreateAIGUI()
{
    QWidget* widget_AI = new QWidget();

    m_label_AI_msg = new QLabel("AI:");
    m_plaintextEdit_AI_msg = new QPlainTextEdit();
    QVBoxLayout* vlayout_ai_msg = new QVBoxLayout();
    vlayout_ai_msg->addWidget(m_label_AI_msg);
    vlayout_ai_msg->addWidget(m_plaintextEdit_AI_msg);

    m_label_AI_msg_input = new QLabel("模拟输入：");
    m_pushButton_addRequest = new QPushButton("输入");
    QHBoxLayout* hlayout_input = new QHBoxLayout();
    hlayout_input->addWidget(m_label_AI_msg_input);
    hlayout_input->addWidget(m_pushButton_addRequest);

    m_plaintextEdit_AI_input = new QPlainTextEdit();
    QVBoxLayout* vlayout_input = new QVBoxLayout();
    vlayout_input->addLayout(hlayout_input);
    vlayout_input->addWidget(m_plaintextEdit_AI_input);

    // 第一层布局
    QHBoxLayout* hlayout_1 = new QHBoxLayout();
    hlayout_1->addLayout(vlayout_ai_msg);
    hlayout_1->addLayout(vlayout_input);

    m_label_AI_msg_status = new QLabel("消息队列状态");
    m_plaintextEdit_AI_status = new QPlainTextEdit();
    QVBoxLayout* vlayout_status = new QVBoxLayout();
    vlayout_status->addWidget(m_label_AI_msg_status);
    vlayout_status->addWidget(m_plaintextEdit_AI_status);

    m_label_AI_reply = new QLabel("回复：");
    m_plaintextEdit_AI_reply = new QPlainTextEdit();
    QVBoxLayout* vlayout_reply = new QVBoxLayout();
    vlayout_reply->addWidget(m_label_AI_reply);
    vlayout_reply->addWidget(m_plaintextEdit_AI_reply);
    // 第二层布局
    QHBoxLayout* hlayout_2 = new QHBoxLayout();
    hlayout_2->addLayout(vlayout_status, 5);
    hlayout_2->addLayout(vlayout_reply, 5);

    QVBoxLayout* vlayout_ai = new QVBoxLayout(widget_AI);
    vlayout_ai->addLayout(hlayout_1);
    vlayout_ai->addLayout(hlayout_2);

    connect(m_pushButton_addRequest, &QPushButton::clicked, this, [this]() {
        QString text = this->m_plaintextEdit_AI_input->toPlainText();
        this->m_plaintextEdit_AI_input->clear();
        JsonPacket pkt;
        pkt.replyId = -1;
        pkt.sender = nullptr;
        pkt.json = QJsonObject({
            {"message_body", text},
            {"type", REQUEST_AI}
            });
        this->m_requester->AppendRequest(pkt);
        });
    return widget_AI;
}

void ChildNetClient::ClassificationRecvPkt(const JsonPacket& pkt)
{
    if (pkt.replyId >= 0)
    {
        this->m_dispatcher->SubmitToSend(pkt);
    }
    else
    {

        return;
    }
}

// 筛选接收消息
void ChildNetClient::ClassificationAIReplyPKT(const JsonPacket& pkt)
{
    if (pkt.replyId >= 0)
    {
        this->m_sendQueue.enqueue(pkt);
    }
    else
    {

    }
    return;
}