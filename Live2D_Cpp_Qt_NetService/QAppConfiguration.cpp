#include "QAppConfiguration.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QStandardPaths>

ConfigMgr& ConfigMgr::instance()
{
    static ConfigMgr ins;
    return ins;
}

void ConfigMgr::Init()
{
    // 把工作目录切到 exe 所在目录
    QString exeDir = QCoreApplication::applicationDirPath();
    QDir::setCurrent(exeDir);

    // 构造配置文件全路径
    m_filePath = exeDir + "/config.base.json";

    // 尝试读取文件内容
    QFile file(m_filePath);
    if (file.exists() && file.open(QIODevice::ReadOnly)) 
    {
        QByteArray raw = file.readAll();
        file.close();
        QJsonDocument doc = QJsonDocument::fromJson(raw);
        if (doc.isObject())
            m_obj = doc.object();
    }

    // 注册退出时自动保存
    qAddPostRoutine(AutoSave);
}

void ConfigMgr::Save()
{
    QFile file(m_filePath);
    if (file.open(QIODevice::WriteOnly)) 
    {
        QJsonDocument doc(m_obj);
        file.write(doc.toJson(QJsonDocument::Indented));
        file.close();
    }
}

void ConfigMgr::AutoSave()
{
    instance().Save();
}

// ---------- 模板实现 ----------
template<typename T>
void ConfigMgr::SetValue(const QString& key, const T& val)
{
    m_obj[key] = QJsonValue::fromVariant(QVariant::fromValue(val));
}

template<typename T>
T ConfigMgr::GetValue(const QString& key, const T& defaultVal) const
{
    auto it = m_obj.find(key);
    if (it == m_obj.end())
        return defaultVal;
    return it->toVariant().value<T>();
}

/* ---------- 快捷接口 ---------- */
bool ConfigMgr::IsDebugWindowEnabled() const
{
    return GetValue<bool>("use_debug_window", false);
}

void ConfigMgr::SetDebugWindowEnabled(bool on)
{
    SetValue<bool>("use_debug_window", on);
}

quint16 ConfigMgr::GetPluginPort() const
{
    return GetValue<quint16>("plugin_server_port", 19723);
}
