#include "ChildNetClient.h"
#include "QAppConfiguration.h"
#include <QApplication>

int __cdecl MyReportHook(int reportType, char* msg, int* retVal)
{
    // 只要是 _CRT_ASSERT 就立即断点
    if (reportType == _CRT_ASSERT)
    {
        __debugbreak();          // 调试器立刻中断
        *retVal = 1;             // 告诉 CRT “已处理”
        return TRUE;             // 不再弹窗
    }
    return FALSE;                // 其他报告走默认流程
}

int main(int argc, char* argv[])
{
    //_CrtSetReportHook(MyReportHook);   // 安装钩子
    //// 打开全检查标志
    //_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_CHECK_ALWAYS_DF);

    QApplication a(argc, argv);

    // 初始化配置
    ConfigMgr::instance().Init();

    ChildNetClient& client = ChildNetClient::instance();
    client.SetGuiEnabled(ConfigMgr::instance().IsDebugWindowEnabled());
    quint16 port_plugin = ConfigMgr::instance().GetPluginPort();
    client.SetPluginPort(port_plugin);
    quint16 port_father = (argc >= 2 ? QString(argv[1]).toUShort() : 19724);
	client.SetModelPort(port_father);
    client.CreateGui();              // 创建调试窗口
    client.Start();

    QObject::connect(&a, &QCoreApplication::aboutToQuit, [&client]() {
        client.Stop();
        });
    return a.exec();
}

// count line 3902