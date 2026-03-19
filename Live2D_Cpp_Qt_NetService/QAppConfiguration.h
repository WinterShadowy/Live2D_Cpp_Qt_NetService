/*
* 
* 读取配置
* 
*/

#pragma once

#include <QJsonObject>
#include <QString>

class ConfigMgr
{
public:
    static ConfigMgr& instance();          // 单例入口
    void Init();                           // 切工作目录并加载 json，main 里调用一次即可

    // 通用读写（模板可支持 bool/int/double/QString/...）
    template<typename T>
    void SetValue(const QString& key, const T& val);
    template<typename T>
    T GetValue(const QString& key, const T& defaultVal = {}) const;

    void Save();                           // 立即序列化到磁盘
    bool IsDebugWindowEnabled() const;     // 快捷接口
    void SetDebugWindowEnabled(bool on);
    quint16 GetPluginPort() const;

private:
    ConfigMgr() = default;
    ~ConfigMgr() = default;
    Q_DISABLE_COPY_MOVE(ConfigMgr)

        QJsonObject m_obj;
    QString     m_filePath;
    static void AutoSave();                // 给 qAddPostRoutine 用
};