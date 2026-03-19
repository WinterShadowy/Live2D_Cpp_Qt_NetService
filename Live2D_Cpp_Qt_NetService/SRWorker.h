/*
* 
* 处理IO的线程
* 
*/

#pragma once

#include "ThreadQueue.h"
#include "PublicDataStruct.h"

#include <QObject>
#include <QTcpSocket>
#include <QThread>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QtEndian>
#include <QTimer>

// 发送线程
class SendThread : public QObject
{
    Q_OBJECT
public:
    explicit SendThread(QTcpSocket* sock, SafeQueue<JsonPacket>* queue, QObject* parent = nullptr);
    
public slots:
    void run();          // 在子线程里执行
private:
    QTcpSocket* m_sock;
    SafeQueue<JsonPacket>* m_queue;

signals:
    void transmitJsonPacketToRecvThread(const JsonPacket& obj);    // 转发到消息接收线程
};

// 接收线程
// ========== 首次接收 ==========
class FirstRecv : public QObject
{
    Q_OBJECT
public:
    explicit FirstRecv(QTcpSocket* sock, QObject* parent = nullptr);

public slots:
    void start();            // 在接收线程的事件循环中启动首包逻辑
    void onReadyRead();      // readyRead 驱动
    void onTimeout();        // 超时处理

signals:
    void firstJsonOk(const QJsonObject& json);   // 把首包内容带出去
    void firstJsonTimeout();

private:
    QTcpSocket* m_sock = nullptr;
    QByteArray   m_buf;
    qint32       m_expect = 0;
    QTimer* m_timer = nullptr;
};


// ========== 持续接收 ==========
class ContinousRecv : public QObject
{
    Q_OBJECT
public:
    explicit ContinousRecv(QTcpSocket* sock, SafeQueue<JsonPacket>* queue, QObject* parent = nullptr);

    //void SetPktBuffer(const JsonPacket& pkt);
public slots:
    void recvNext();               // 由 readyRead 驱动
    void SetPktBuffer(const JsonPacket& pkt);
signals:
    void recvJson(JsonPacket pkt);
    void sendFrontPak(QJsonObject pkt);
private:
    QTcpSocket* m_sock;
    SafeQueue<JsonPacket>* m_queue;
    JsonPacket m_JsonPacket;
    qint32 m_expect = 0;
};