#include "Live2D_Cpp_Qt_NetService.h"

Live2D_Cpp_Qt_NetService::Live2D_Cpp_Qt_NetService(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::Live2D_Cpp_Qt_NetServiceClass())
{
    ui->setupUi(this);
}

Live2D_Cpp_Qt_NetService::~Live2D_Cpp_Qt_NetService()
{
    delete ui;
}