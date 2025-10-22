#pragma once
#pragma execution_character_set("utf-8")

#include <QMainWindow>
#include <memory>

#include "ui_DriverLoaderPro.h"
#include "DriverLoad.h"
#include "myutils.hpp"

#pragma comment(lib, "ntdll.lib")

class QButtonGroup;
class QFileDialog;
class QDragEnterEvent;
class QDropEvent;

class DriverLoaderPro : public QMainWindow
{
	Q_OBJECT

public:
	explicit DriverLoaderPro(QWidget *parent = nullptr);
	~DriverLoaderPro() override;

protected:
	void dragEnterEvent(QDragEnterEvent* event) override;
	void dropEvent(QDropEvent* event) override;

private:
	void Error_Out();

private slots:
	void SLOT_Open_File();
	void SLOT_Register_Driver();
	void SLOT_Start_Driver();
	void SLOT_Stop_Driver();
	void SLOT_UnRegister_Driver();
	void SLOT_Send();

private:
	std::unique_ptr<Ui::DriverLoaderProClass> ui;
	std::unique_ptr<DriverLoad> _DriverLoad;
	std::unique_ptr<QButtonGroup> Input_QButtonGroup;
	std::unique_ptr<QButtonGroup> Output_QButtonGroup;
};