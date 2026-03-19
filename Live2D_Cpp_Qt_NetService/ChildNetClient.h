#pragma once
#include <QObject>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>
#include <QTcpSocket>
#include <QThread>
#include <QQueue>
#include <QMutex>
#include <QWaitCondition>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QLabel>
#include <QWidget>
#include <QTabWidget>
#include <QTimer>

#include "ThreadQueue.h"
#include "SRWorker.h"
#include "dispatcher.h"
#include "AIRequest.h"
#include "PublicDataStruct.h"

// 客户端
class ChildNetClient : public QObject
{
    Q_OBJECT
public:
    static ChildNetClient& instance();
    // 启动线程并连接
    void Start();          
    // 退出
    void Stop();
    // UI 层调用
    void _SendMessage(const JsonPacket& pkt);  
    void _SendMessage(const QJsonObject& obj);
    // 是否启用 UI
    bool GuiEnabled() const;
    // 设置是否启用 UI
    void SetGuiEnabled(bool v);
    // 设置监听插件的端口
    void SetPluginPort(quint16 port);
    // 设置模型的端口
	void SetModelPort(quint16 port);

    // 调试窗口
    void CreateGui();
private:
    //  构造函数 & 析构函数
    explicit ChildNetClient(QObject* parent = nullptr);
    ~ChildNetClient();
    Q_DISABLE_COPY(ChildNetClient)
        
    // 检查模板
    bool CheckTemplate(QJsonObject jsonObj);
    // 启用插件服务
    bool  CheckTemplate();
    // 启动服务 - 模型窗口相关
    void StartModelTCPServer_V_3(quint16 port);
    void StartModelTCPServer_V_4(quint16 port);
    // 启动服务 - 插件窗口相关
	void StartDispatcherServer(quint16 port);
    // 启动服务 - AI窗口相关
    void StartAIServer();
    // 加入发送队列
    void EnqueueSend(const JsonPacket& pkt);
    // 加入接收队列
    void EnqueueRecv(const JsonPacket& pkt);
    // 创建 GUI - 父窗口相关
    QWidget* CreateModelGUI();
    // 创建 GUI - 插件相关
    QWidget* CreatePluginGUI();
    // 创建 GUI - AI相关
    QWidget* CreateAIGUI();
private slots:
    void ClassificationAIReplyPKT(const JsonPacket& pkt); // 接收消息分类
    void ClassificationRecvPkt(const JsonPacket& pkt);
private:
    bool m_enableGui = false;  // 是否启用 GUI
    QJsonObject jsonTemplate;   // AI请求模板

    QWidget* m_window = nullptr;        // 调试窗口
    QTabWidget* m_tabWidget = nullptr;  //  选项卡

    // 父窗口相关
    QLabel* m_label_input = nullptr;        // 输入
    QLabel* m_label_output = nullptr;       // 输出
    QLabel* m_label_status = nullptr;       // 状态
    QPlainTextEdit* m_plaintextEdit_input = nullptr;        // 输入
    QPlainTextEdit* m_plaintextEdit_output = nullptr;       // 输出
    QPlainTextEdit* m_plaintextEdit_queueInfo = nullptr;    // 队列信息
    QPushButton* m_pushbutton_sendMessage = nullptr;        // 发送

    // 插件相关
    QLabel* m_label_plugin_msg = nullptr;       // 收到的消息
    QLabel* m_label_plugin_prompt = nullptr;    // 提示
    QLabel* m_label_plugin_msg_input = nullptr; // 添加消息到队列
    QPlainTextEdit* m_plaintextEdit_plugin_msg = nullptr;       // 消息
    QPlainTextEdit* m_plaintextEdit_plugin_prompt = nullptr;    // 提示
    QPlainTextEdit* m_plaintextEdit_plugin_input = nullptr;     // 添加消息输入
    QPushButton* m_pushbutton_addPluginRequest = nullptr;     // 添加请求

    // AI相关
    QLabel* m_label_AI_msg = nullptr;       // 待请求的消息
	QLabel* m_label_AI_reply = nullptr;     // 回复
	QLabel* m_label_AI_msg_status = nullptr;    // 消息队列的状态
    QLabel* m_label_AI_msg_input = nullptr;     // 添加消息
	QPlainTextEdit* m_plaintextEdit_AI_msg = nullptr;       // 消息
	QPlainTextEdit* m_plaintextEdit_AI_reply = nullptr;     // 提示
	QPlainTextEdit* m_plaintextEdit_AI_status = nullptr;    // 消息队列的状态
    QPlainTextEdit* m_plaintextEdit_AI_input = nullptr;     // 添加消息
    QPushButton* m_pushButton_addRequest = nullptr;         // 添加请求

    SafeQueue<JsonPacket> m_sendQueue;  // 发送消息队列
    SafeQueue<JsonPacket> m_recvQueue;  // 接收消息队列

    QThread* m_sendThreadObj = nullptr; // 线程 - 发送
    QThread* m_recvThreadObj = nullptr; // 线程 - 接收
	QThread* m_firstThreadObj = nullptr; // 线程 - 首次接收
    SendThread* m_sendWorker = nullptr; // 发送
    FirstRecv* m_firstRecvWorker = nullptr; // 首次接收
    ContinousRecv* m_recvWorker = nullptr; // 接收

    AiRequester* m_requester;        // AI请求类
    JsonDispatcher* m_dispatcher;    // 分类器类

    quint16 m_port_plugin = 19723;  // 插件通信端口
    quint16 m_port_model = 19724;   // 模型窗口通信窗口
    
    unsigned int m_count = 0;
    QTcpSocket* m_socket = nullptr;
    JsonPacket* jsonPkt;
signals:
    void sigRecvJson(const QJsonObject& obj);  // 收到JSON
    void jsonTemplateOK();
    void jsonTemplateError();
};