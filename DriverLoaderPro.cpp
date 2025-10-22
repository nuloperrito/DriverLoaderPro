#include "DriverLoaderPro.h"

#include <QFileDialog>
#include <QButtonGroup>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QUrl>
#include <vector>

using namespace std;

DriverLoaderPro::DriverLoaderPro(QWidget *parent)
	: QMainWindow(parent),
	  ui(make_unique<Ui::DriverLoaderProClass>()),
	  _DriverLoad(make_unique<DriverLoad>()),
	  Input_QButtonGroup(make_unique<QButtonGroup>(this)),
	  Output_QButtonGroup(make_unique<QButtonGroup>(this))
{
	ui->setupUi(this); 
	setAcceptDrops(true);
	ui->OutPut_TextEdit->setFocusPolicy(Qt::NoFocus);
	this->setFixedSize(this->width(), this->height());

	Input_QButtonGroup->addButton(ui->Input_Ascii_Button);
	Input_QButtonGroup->addButton(ui->Input_Unicode_Button);
	Input_QButtonGroup->addButton(ui->Input_Hex_Button);

	Output_QButtonGroup->addButton(ui->Output_Ascii_Button);
	Output_QButtonGroup->addButton(ui->Output_Unicode_Button);
	Output_QButtonGroup->addButton(ui->Output_Hex_Button);

	connect(ui->Open_File_Button, &QPushButton::clicked, this, &DriverLoaderPro::SLOT_Open_File);
	connect(ui->Register_Driver_Button, &QPushButton::clicked, this, &DriverLoaderPro::SLOT_Register_Driver);
	connect(ui->Start_Driver_Button, &QPushButton::clicked, this, &DriverLoaderPro::SLOT_Start_Driver);
	connect(ui->Stop_Driver_Button, &QPushButton::clicked, this, &DriverLoaderPro::SLOT_Stop_Driver);
	connect(ui->UnRegister_Driver_Button, &QPushButton::clicked, this, &DriverLoaderPro::SLOT_UnRegister_Driver);
	connect(ui->Send_Button, &QPushButton::clicked, this, &DriverLoaderPro::SLOT_Send);

	ui->Input_Ascii_Button->setChecked(true);
	ui->Input_Size_LineEdit->setText("1024");
	ui->Output_Size_LineEdit->setText("1024");
}

DriverLoaderPro::~DriverLoaderPro() = default;

void DriverLoaderPro::SLOT_Open_File()
{

	const QString file_path = QFileDialog::getOpenFileName(this, tr("Open Driver File"), "", tr("System Files (*.sys);;All Files (*)"));
	if (!file_path.isEmpty() && _DriverLoad->Init(file_path.toStdString()))
	{
		ui->Driver_Path_lineEdit->setText(file_path);
	}
}

void DriverLoaderPro::Error_Out()
{
	wchar_t* temp_buffer = nullptr;

	DWORD error_code = _DriverLoad->_Last_Error;

	if (FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
		nullptr,
		error_code,
		MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
		reinterpret_cast<LPWSTR>(&temp_buffer),
		0,
		nullptr))
	{
		QString errorText = QString("Result = %1: %2")
			.arg(error_code)
			.arg(QString::fromWCharArray(temp_buffer).trimmed());

		ui->Error_Lable->setText(errorText);
		LocalFree(temp_buffer);
	}
	else
	{
		ui->Error_Lable->setText(QString("Result = %1: Unknown error.").arg(error_code));
	}
}

void DriverLoaderPro::SLOT_Register_Driver()
{
	bool result = false;
	if (ui->_Nt_Load_checkBox->isChecked())
	{
		result = _DriverLoad->Nt_Register_Driver();
	}
	else if (ui->MiniFilter_checkBox->isChecked())
	{
		result = _DriverLoad->Minifilter_Register_Driver();
	}
	else
	{
		result = _DriverLoad->Register_Driver();
	}

	if (result)
	{
		ui->Error_Lable->setText("Registered!");
	}
	else
	{
		Error_Out();
	}
}

void DriverLoaderPro::SLOT_Start_Driver()
{
	bool result = ui->_Nt_Load_checkBox->isChecked() ? _DriverLoad->Nt_Start_Driver() : _DriverLoad->Start_Driver();
	if (result)
	{
		ui->Error_Lable->setText("Started!");
	}
	else
	{
		Error_Out();
	}
}

void DriverLoaderPro::SLOT_Stop_Driver()
{
	bool result = ui->_Nt_Load_checkBox->isChecked() ? _DriverLoad->Nt_Stop_Driver() : _DriverLoad->Stop_Driver();
	if (result)
	{
		ui->Error_Lable->setText("Stopped!");
	}
	else
	{
		Error_Out();
	}
}

void DriverLoaderPro::SLOT_UnRegister_Driver()
{
	bool result = ui->_Nt_Load_checkBox->isChecked() ? _DriverLoad->Nt_UnRegister_Driver() : _DriverLoad->UnRegister_Driver();
	if (result)
	{
		ui->Error_Lable->setText("UnRegistered!");
	}
	else
	{
		Error_Out();
	}
}

void DriverLoaderPro::SLOT_Send()
{
	QString deviceName = ui->Device_Name_LineEdit->text();
	if (deviceName.isEmpty())
	{
		ui->Error_Lable->setText("Error: Device Name cannot be empty");
		return;
	}

	const string fullDevicePath = "\\\\.\\" + deviceName.toStdString();
	HANDLE handle = CreateFileA(fullDevicePath.c_str(),
								GENERIC_READ | GENERIC_WRITE,
								0,
								nullptr,
								OPEN_EXISTING,
								FILE_ATTRIBUTE_NORMAL,
								nullptr);

	if (handle == INVALID_HANDLE_VALUE)
	{
		Error_Out();
		return;
	}

	bool is_hex_ok;
	DWORD control_code = ui->Control_LineEdit->text().toULong(&is_hex_ok, ui->Hex_checkBox->isChecked() ? 16 : 10);
	DWORD input_length = ui->Input_Size_LineEdit->text().toULong();
	DWORD output_length = ui->Output_Size_LineEdit->text().toULong();

	vector<char> input_buffer(input_length, 0);
	vector<char> output_buffer(output_length, 0);

	if (ui->Input_Ascii_Button->isChecked())
	{
		QByteArray ascii_data = ui->Input_lineEdit->text().toLocal8Bit();

		memcpy(input_buffer.data(), ascii_data.constData(), min((size_t)ascii_data.length(), (size_t)input_length));
	}
	else if (ui->Input_Unicode_Button->isChecked())
	{
		wstring temp_str = myutils::C_TO_W(ui->Input_lineEdit->text().toStdString());

		memcpy(input_buffer.data(), temp_str.data(), min(temp_str.length() * sizeof(wchar_t), (size_t)input_length));
	}

	DWORD bytes_returned = 0;
	if (DeviceIoControl(handle, control_code, input_buffer.data(), input_length, output_buffer.data(), output_length, &bytes_returned, nullptr))
	{
		ui->Error_Lable->setText("DeviceIoControl SUCCESS");

		if (ui->Output_Ascii_Button->isChecked())
		{

			string result_str(output_buffer.data(), bytes_returned);
			ui->OutPut_TextEdit->setPlainText(QString::fromStdString(result_str));
		}
		else if (ui->Output_Unicode_Button->isChecked())
		{
			wstring result_wstr(reinterpret_cast<wchar_t *>(output_buffer.data()), bytes_returned / sizeof(wchar_t));
			ui->OutPut_TextEdit->setPlainText(QString::fromStdWString(result_wstr));
		}
	}
	else
	{
		Error_Out();
	}

	CloseHandle(handle);
}

void DriverLoaderPro::dragEnterEvent(QDragEnterEvent* event)
{
	if (event->mimeData()->hasUrls())
	{
		const QList<QUrl> urls = event->mimeData()->urls();
		if (!urls.isEmpty())
		{
			const QString filePath = urls.first().toLocalFile();
			if (urls.size() == 1 && filePath.endsWith(".sys", Qt::CaseInsensitive))
			{
				event->acceptProposedAction();
			}
		}
	}
}

void DriverLoaderPro::dropEvent(QDropEvent* event)
{
	const QList<QUrl> urls = event->mimeData()->urls();
	if (!urls.isEmpty())
	{
		const QString filePath = urls.first().toLocalFile();
		if (!filePath.isEmpty() && _DriverLoad->Init(filePath.toStdString()))
		{
			ui->Driver_Path_lineEdit->setText(filePath);
			event->acceptProposedAction();
		}
	}
}