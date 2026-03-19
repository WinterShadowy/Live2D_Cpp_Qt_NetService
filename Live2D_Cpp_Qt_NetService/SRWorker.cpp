/*
*
*/

#include "SRWorker.h"
#include <QJsonDocument>
#include <QTime>
#include <QJsonObject>

/*----------------  SendThread  ----------------*/
SendThread::SendThread(QTcpSocket* sock, SafeQueue<JsonPacket>* queue, QObject* parent)
    : QObject(parent), m_sock(sock), m_queue(queue) 
{
}

void SendThread::run()
{
    while (!QThread::currentThread()->isInterruptionRequested())
    {
        JsonPacket pkt;
        if (!m_queue->dequeue(pkt, 100)) 
            continue;

        QJsonDocument doc(pkt.json);
        QByteArray payload = doc.toJson(QJsonDocument::Compact);
        if (payload.size() > 100000)
            continue;

        // ���Ͳ�ת��
        emit transmitJsonPacketToRecvThread(pkt);  // ���߳�ת���������߳�

        quint32 len = qToBigEndian<quint32>(payload.size());

        // Use invokeMethod to execute write in socket's thread to avoid cross-thread access
        QTcpSocket* socket = m_sock;
        QMetaObject::invokeMethod(socket, [socket, len, payload]() {
            if (socket->state() == QAbstractSocket::ConnectedState) {
                socket->write(reinterpret_cast<const char*>(&len), 4);
                socket->write(payload);
                socket->flush();
            }
        }, Qt::QueuedConnection);
    }
}

/*----------------  RecvThread  ----------------*/
/* ---------- FirstRecv ---------- */
// ���챣�ֲ���
FirstRecv::FirstRecv(QTcpSocket* sock, QObject* parent)
    : QObject(parent), m_sock(sock), m_timer(nullptr), m_expect(0)
{
}

// �ڽ����̵߳��¼�ѭ���������װ��߼�
void FirstRecv::start()
{
    if (!m_sock) 
    {
        emit firstJsonTimeout();
        return;
    }

    m_buf.clear();
    m_expect = 0;

    if (!m_timer) 
    {
        m_timer = new QTimer(this);
        m_timer->setSingleShot(true);
        connect(m_timer, &QTimer::timeout, this, &FirstRecv::onTimeout);
    }
    m_timer->start(4000); // 4s ��ʱ��������Ҫ������

    // �� socket �� this ��ͬһ�߳�ʱ��AutoConnection ���� DirectConnection��������߳����� QueuedConnection��
    connect(m_sock, &QTcpSocket::readyRead, this, &FirstRecv::onReadyRead, Qt::QueuedConnection);
}

// readyRead ������ȡ��֧�ֶַΣ�
void FirstRecv::onReadyRead()
{
    if (!m_sock) 
        return;

    while (m_sock->bytesAvailable() > 0)
    {
        if (m_expect == 0) 
        {
            if (m_sock->bytesAvailable() < 4)
                return; // �ȴ������ֽڵ���

            quint32 netlen = 0;
            qint64 r = m_sock->read(reinterpret_cast<char*>(&netlen), 4);
            if (r != 4) 
            {
                if (m_timer) 
                    m_timer->stop();
                // ��ȫ�Ͽ��������� socket �ĵ� this ������
                disconnect(m_sock, &QTcpSocket::readyRead, this, &FirstRecv::onReadyRead);
                emit firstJsonTimeout();
                return;
            }
            m_expect = qFromBigEndian<quint32>(netlen);
            if (m_expect <= 0 || m_expect > 100000) 
            {
                if (m_timer) 
                    m_timer->stop();
                disconnect(m_sock, &QTcpSocket::readyRead, this, &FirstRecv::onReadyRead);
                emit firstJsonTimeout();
                return;
            }
            m_buf.clear();
        }

        qint64 need = m_expect - m_buf.size();
        qint64 avail = m_sock->bytesAvailable();
        qint64 toRead = qMin(avail, need);
        if (toRead > 0) 
        {
            m_buf.append(m_sock->read(toRead));
        }

        if (m_buf.size() < m_expect)
            return; // ��û�������ȴ��´� readyRead

        // �����ˣ����� JSON
        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(m_buf, &err);

        if (m_timer) 
            m_timer->stop();
        disconnect(m_sock, &QTcpSocket::readyRead, this, &FirstRecv::onReadyRead);

        if (err.error == QJsonParseError::NoError && doc.isObject()) 
        {
            emit firstJsonOk(doc.object());
            return;
        }
        else 
        {
            emit firstJsonTimeout();
            return;
        }
    }
}

void FirstRecv::onTimeout()
{
    if (m_sock) 
    {
        disconnect(m_sock, &QTcpSocket::readyRead, this, &FirstRecv::onReadyRead);
    }
    emit firstJsonTimeout();
}

/* ---------- ContinousRecv ---------- */
ContinousRecv::ContinousRecv(QTcpSocket* sock, SafeQueue<JsonPacket>* queue, QObject* parent)
    : QObject(parent), m_sock(sock), m_queue(queue)
{
}

void ContinousRecv::recvNext()
{
    if (QThread::currentThread()->isInterruptionRequested())
        return;
    if (!m_sock->isValid()) 
        return;
    while (m_sock->bytesAvailable() > 0)
    {
        if (m_expect == 0 && m_sock->bytesAvailable() >= 4)
        {
            quint32 net;
            m_sock->read(reinterpret_cast<char*>(&net), 4);
            m_expect = qFromBigEndian<quint32>(net);
            if (m_expect > 100000) // ����������λ����
            { 
                m_expect = 0; 
                continue; 
            } 
        }
        if (m_expect > 0 && m_sock->bytesAvailable() >= m_expect)
        {
            QByteArray buf = m_sock->read(m_expect);
            m_expect = 0;
            QJsonDocument doc = QJsonDocument::fromJson(buf);
            if (!doc.isNull())
            {
                QJsonObject docBuf = doc.object();
                emit sendFrontPak(docBuf);
            }
        }
        else
        {
            break;   // ���Ȳ��������´� readyRead
        }
    }
}

void ContinousRecv::SetPktBuffer(const JsonPacket& pkt)
{
    this->m_JsonPacket.replyId = pkt.replyId;
    this->m_JsonPacket.json = std::move(pkt.json);
    this->m_JsonPacket.sender = std::move(pkt.sender);
    return;
}