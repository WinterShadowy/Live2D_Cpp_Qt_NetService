/*
* 
* Queue模板
* 
*/

#pragma once

#include <QQueue>
#include <QMutex>
#include <QWaitCondition>

/* 线程安全队列模板 */
template<typename T>
class SafeQueue
{
public:
    T front() const;
    T takefront();
    void enqueue(const T& t);
    bool dequeue(T& t, int timeout = -1);
    bool dequeue(int timeout = -1);
    bool isEmpty() const;
    int size() const;
    void clear();
private:
    mutable QMutex      m_mutex;
    QWaitCondition      m_cv;
    QQueue<T>           m_queue;
};

template<typename T>
inline T SafeQueue<T>::front() const
{
	QMutexLocker lk(&m_mutex);
	if (!m_queue.isEmpty())
		return m_queue.front();
    return T();
}

template<typename T>
inline T SafeQueue<T>::takefront()
{
    QMutexLocker lk(&m_mutex);
    if (m_queue.isEmpty())
        return T();              // 返回默认构造，不触发 dequeue
    T t = m_queue.dequeue();
    m_cv.wakeOne();
    return t;
}

template<typename T>
inline void SafeQueue<T>::enqueue(const T& t)
{
    QMutexLocker lk(&m_mutex);
    m_queue.enqueue(t);
    m_cv.wakeOne();
}

template<typename T>
bool SafeQueue<T>::dequeue(T& t, int timeout)
{
    QMutexLocker lk(&m_mutex);
    if (m_queue.isEmpty())
        m_cv.wait(&m_mutex, timeout);
    if (m_queue.isEmpty())
        return false;
    t = m_queue.dequeue();
    return true;
}

template<typename T>
inline bool SafeQueue<T>::dequeue(int timeout)
{
    QMutexLocker lk(&m_mutex);
    if (m_queue.isEmpty())
        m_cv.wait(&m_mutex, timeout);
    if (m_queue.isEmpty())
        return false;
    m_queue.dequeue();
    return true;
}

template<typename T>
bool SafeQueue<T>::isEmpty() const
{
    QMutexLocker lk(&m_mutex);
    return this->m_queue.isEmpty();
}

template<typename T>
int SafeQueue<T>::size() const
{
    return this->m_queue.size();
}

template<typename T>
inline void SafeQueue<T>::clear()
{
    QMutexLocker lk(&m_mutex);
    this->m_queue.clear();
    return;
}
