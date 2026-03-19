#pragma once

#include <QtWidgets/QWidget>
#include "ui_Live2D_Cpp_Qt_NetService.h"

QT_BEGIN_NAMESPACE
namespace Ui { class Live2D_Cpp_Qt_NetServiceClass; };
QT_END_NAMESPACE

class Live2D_Cpp_Qt_NetService : public QWidget
{
    Q_OBJECT

public:
    Live2D_Cpp_Qt_NetService(QWidget *parent = nullptr);
    ~Live2D_Cpp_Qt_NetService();

private:
    Ui::Live2D_Cpp_Qt_NetServiceClass *ui;
};

