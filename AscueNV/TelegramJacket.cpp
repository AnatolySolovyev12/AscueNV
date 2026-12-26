#include "TelegramJacket.h"

TelegramJacket::TelegramJacket(QWidget* parent)
	: QMainWindow(parent), destructionAndResurecctionTimer(new QTimer)
{
	setupLongPoll();

	fullTimeWork = QDateTime::currentDateTime();

	trayIcon = new QSystemTrayIcon(this);
	trayIcon->setIcon(QIcon(QCoreApplication::applicationDirPath() + "\\icon.png"));

	validChatIdInMassive();

	QMenu* menu = new QMenu(this);
	QAction* restoreAction = menu->addAction("CMD open and connect");
	QAction* restoreActionHide = menu->addAction("CMD disconnect");
	QAction* quitAction = menu->addAction("Exit");

	connect(restoreAction, &QAction::triggered, this, &TelegramJacket::cmdOpen);
	connect(restoreActionHide, &QAction::triggered, this, &TelegramJacket::cmdClose);
	connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);

	trayIcon->setContextMenu(menu);
	trayIcon->setVisible(true);

	connect(trayIcon, &QSystemTrayIcon::activated, this, &TelegramJacket::iconActivated);

	restartWatchDogs();

	connect(destructionAndResurecctionTimer, &QTimer::timeout, this, &TelegramJacket::restartLongPoll);
}


TelegramJacket::~TelegramJacket()
{
}

void TelegramJacket::restartLongPoll()
{
	destructionAndResurecctionTimer->stop();

	if (longPollThread && longPollThread->isRunning()) {

		emit stopNetworkConnectionSignal(); // сигнал для принудительной остановки LongPoll

		longPollThread->requestInterruption();

		connect(longPollThread, &QThread::finished, this, [this]() { // по сигналу об остановке потока удаляем его и вложенный объект телеги
			disconnect(longPollThread, nullptr, nullptr, nullptr);
			disconnect(longPollWorker, nullptr, nullptr, nullptr);
			longPollWorker->deleteLater();
			longPollThread->deleteLater();
			longPollWorker = nullptr;
			longPollThread = nullptr;

			setupLongPoll(); // пересоздаём все эти объекты
			restartWatchDogs(); //делаем ребут
			});

		longPollThread->quit();
	}
	else {
		// Если поток не запущен, просто пересоздаем
		setupLongPoll();
		restartWatchDogs();
	}

	qDebug() << "\n" << QDate::currentDate().toString("dd.MM.yyyy") + " - " + QTime::currentTime().toString() + " was ressurection" << "\n";

	writeMessegeHistory(" was ressurection");
}



void TelegramJacket::setupLongPoll()
{
	longPollWorker = new LongPollWorker();
	longPollThread = new QThread(this);
	longPollWorker->moveToThread(longPollThread);

	connect(longPollThread, &QThread::started, longPollWorker, &LongPollWorker::doLongPoll, Qt::UniqueConnection); // после старта потока сигналим на запуск LongPoll
	connect(longPollWorker, &LongPollWorker::messageReceived, this, &TelegramJacket::onMessageReceived, Qt::UniqueConnection); // приём сообщений из бота
	connect(this, &TelegramJacket::sendMessageRequested, longPollWorker, &LongPollWorker::sendMessegeInTg, Qt::UniqueConnection); // отправка сигнала с сообщением в бота который в отбельном потоке
	connect(this, &TelegramJacket::sendVectorPhoto, longPollWorker, &LongPollWorker::sendPhotoInTg, Qt::UniqueConnection); // отправка сигнала с сообщением в бота который в отбельном потоке

	connect(longPollWorker, &LongPollWorker::resetWatchDogs, this, &TelegramJacket::restartWatchDogs, Qt::UniqueConnection);
	connect(this, &TelegramJacket::stopNetworkConnectionSignal, longPollWorker, &LongPollWorker::stopLongPoll, Qt::UniqueConnection);

	longPollThread->start();
}



void TelegramJacket::restartWatchDogs()
{
	destructionAndResurecctionTimer->stop();
	destructionAndResurecctionTimer->start(300000);
}



void TelegramJacket::setIntervalAfterGetString(const int64_t any) // автовывод сообщения после получения текущих от счётчика
{
	serialStringForProtocolinTelegram = resultMassive.find(any).value()->getSerialStringForProtocol();

	if ((serialStringForProtocolinTelegram == "*102" || serialStringForProtocolinTelegram == "*104" || serialStringForProtocolinTelegram == "*106") && !stopVector)
	{
		if (resultMassiveVector.find(any) != resultMassiveVector.constEnd())
		{
			delete resultMassiveVector.find(any).value();
			resultMassiveVector.find(any).value() = nullptr;
			resultMassiveVector.find(any).value() = new VectorImage(this);
			resultMassiveVector.find(any).value()->setKey(any);
			resultMassiveVector.find(any).value()->generalFunc(resultMassive.find(any).value()->returnResultString());
			emit sendVectorPhoto(any, (QString::number(any).toStdString() + photoFilePath), photoMimeType);
		}
		else
		{
			resultMassiveVector.insert(any, new VectorImage(this));
			resultMassiveVector.find(any).value()->setKey(any);
			resultMassiveVector.find(any).value()->generalFunc(resultMassive.find(any).value()->returnResultString());
			emit sendVectorPhoto(any, (QString::number(any).toStdString() + photoFilePath), photoMimeType);
		}
	}

	emit sendMessageRequested(any, resultMassive.find(any).value()->returnResultString().toStdString());

	stopVector = false;
}



void TelegramJacket::setStopForVector() // автовывод сообщения после получения текущих от счётчика
{
	stopVector = true;
}



void TelegramJacket::iconActivated(QSystemTrayIcon::ActivationReason reason)
{
	if (reason == QSystemTrayIcon::ActivationReason::DoubleClick) // требуется корректировка вывода часов переведённых в сутки или в часах свыше 24
	{
		qint64 test = fullTimeWork.secsTo(QDateTime::currentDateTime());
		QString days = QString::number(test / 86400);
		trayIcon->showMessage("All time from start:", "Days " + days + " Time " + QTime(0, 0, 0).addSecs(test % 86400).toString() + " rm " + QString::number(resultMassive.size()), QSystemTrayIcon::Information, 5000);
	}
}



void TelegramJacket::cmdOpen()
{
	AllocConsole(); // Создаем консоль и присоединяем к ней текущий процесс
	FILE* stream; // то через что перенаправляем поток. Без данной переменной приложение будет крашится
	freopen_s(&stream, "CONOUT$", "w", stdout); // Перенаправляем стандартный вывод в CONOUT$
	freopen_s(&stream, "CONOUT$", "w", stderr); // Перенаправляем стандартный вывод ошибок в CONOUT$
}



void TelegramJacket::cmdClose()
{
	qDebug() << "\nProgramm disconnect from console.";

	FreeConsole(); // Отделяем процесс от cmd. После cmd закрываем руками.
}



void TelegramJacket::validChatIdInMassive()
{
	QFile file(QCoreApplication::applicationDirPath() + "\\chatIdMassive.txt");

	if (!file.open(QIODevice::ReadOnly))
	{
		qDebug() << "Error in TelegramJacket::validChatIdInMassive(not find file or other):" << file.error();
	}

	QString line;

	QTextStream in(&file);

	while (!in.atEnd())
	{
		line = in.readLine(12);

		if (chatIdMassive.length() > 20)
		{
			qDebug() << "Error: Max length for chatIdMassive is 20";
			break;
		}

		chatIdMassive.push_back(line);
	}

	file.close();
}



QString TelegramJacket::getTokenFromFile()
{
	QFile file(QCoreApplication::applicationDirPath() + "\\token.txt");

	if (!file.open(QIODevice::ReadOnly))
	{
		qDebug() << "Don't find browse file. Add a directory with a token (token.txt).";
		return 0;
	}

	QTextStream out(&file);

	QString myLine = out.readLine(); // метод readLine() считывает одну строку из потока

	if (myLine == "")
	{
		qDebug() << "Don't find browse file. Add a directory with a token (token.txt).";
		file.close();
		return 0;
	}

	file.close();

	return myLine;
}



void TelegramJacket::writeMessegeHistory(QString any)
{
	QString filename = QCoreApplication::applicationDirPath() + "\\history.txt";
	QFile file(filename);

	// Открываем файл в режиме "Только для записи и дополнения без перезаписи"
	if (file.open(QIODevice::WriteOnly | QIODevice::Append))
	{
		QTextStream out(&file); // поток записываемых данных направляем в файл
		out << QDate::currentDate().toString("dd.MM.yyyy") + " - " + QTime::currentTime().toString() + " - " + any << Qt::endl;
	}
	else
	{
		qWarning("Could not open file");
	}

	file.close();
}



void TelegramJacket::onMessageReceived(QSharedPointer<MyMessageObj>message)
{
	messegeInTelegram = QString::fromStdString(message->text);

	qDebug() << messegeInTelegram;

	writeMessegeHistory(QString::number(message->chat->id) + " - " + messegeInTelegram);

	if (messegeInTelegram == "/start")
	{
		emit sendMessageRequested(message->chat->id, "Ваш ChatID: " + QString::number(message->chat->id).toStdString() +
			"\n<serial> - последние суточные показания, параметры подключения, ID"
			"\n</serial> - текущие значения сети и энергий по направлениям"
			"\n<*serial> - векторная диаграмма с параметрами сети, версия ПО и серийный номер"
			"\n<_serial> - включение реле"
			"\n<>serial> - выключение реле"
			"\n<[date]serial> - суточные тарифные показания на определённую дату (до 31 дня от сегодня)"
			"\n<[00]serial> - текущие тарифные показания"
			"\n<%serial> - проверка доступности устройства (TCP)"
			"\n<&IP:PORT> - проверка доступности хоста (TCP)");
		myChat = message->chat->id;

		messegeInTelegram = "";
		ipFromDbTelegram = "";
		portFromDbTelegram = "";
		currentNeed = false;
		vecNeed = false;
		relayCounterOn = false;
		relayCounterOff = false;
		dailyArchiveBool = false;
		testConnect = false;
		testConnectIpPort = false;
		vecFromIpPort = false;

		return;
	}

	if (messegeInTelegram == "/result")
	{
		if (resultMassive.find(message->chat->id) != resultMassive.constEnd())
		{
			if (resultMassive.find(message->chat->id).value()->returnResultString().toStdString() == "")
				emit sendMessageRequested(message->chat->id, "Нет данных");
			else
				emit sendMessageRequested(message->chat->id, resultMassive.find(message->chat->id).value()->returnResultString().toStdString());
		}
		else
			emit sendMessageRequested(message->chat->id, "Нет данных");

		return;
	}

	if (messegeInTelegram.length() < 6) // Validation messege
	{
		messegeInTelegram = "";
		emit sendMessageRequested(message->chat->id, "Некорректная длина сообщения. Требуется больше.");
		return;
	}

	if (messegeInTelegram.length() > 22) // Validation messege
	{
		messegeInTelegram = "";
		emit sendMessageRequested(message->chat->id, "Некорректная длина сообщения. Требуется меньше.");
		return;
	}

	QRegularExpression strPattern(QString(R"(\[[0-9]{2}\])"));

	QRegularExpressionMatch matchReg = strPattern.match(messegeInTelegram);

	if (matchReg.hasMatch())
	{
		messegeInTelegram.remove(matchReg.captured());
		dailyArchiveString = matchReg.captured().remove("[").remove("]");
		dailyArchiveBool = true;
	}
	else
		qDebug() << "No matches in RegEx for " + messegeInTelegram;

	int counterForSlesh = 0;

	for (auto& val : messegeInTelegram) // Validation messege
	{
		if ((val == '_' || val == '>') && counterForSlesh == 0)
		{
			if (chatIdMassive.indexOf(QString::number(message->chat->id)) == -1)
			{
				emit sendMessageRequested(message->chat->id, "Доступ к этой команде не для Вас (_,_)");
				return;
			}

			if (val == '_')
				relayCounterOn = true;
			else
				relayCounterOff = true;

			counterForSlesh++;
			continue;
		}

		if ((val == '/' || val == '*') && counterForSlesh == 0)
		{
			if (val == '/')
				currentNeed = true;
			else
			{
				vecNeed = true;

				QRegularExpression strPattern(QString(R"([0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,3}\:[0-9]{2,5})"));
				QRegularExpressionMatch matchReg = strPattern.match(messegeInTelegram);

				if (!matchReg.hasMatch())
					vecFromIpPort = false;
				else
				{
					if (message->text.length() == (matchReg.captured().length() + 1))
					{
						vecFromIpPort = true;
						break;
					}
					else
					{
						messegeInTelegram = "";
						emit sendMessageRequested(message->chat->id, "Лишний символ в сообщение вместе с адресом хоста при запросе векторной диаграммы");
						return;
					}
				}
			}

			counterForSlesh++;
			continue;
		}

		if (val == '%' && counterForSlesh == 0)
		{
			testConnect = true;
			counterForSlesh++;
			continue;
		}

		if (val == '&' && counterForSlesh == 0)
		{
			testConnectIpPort = true;
			counterForSlesh++;
			break;
		}

		if (val.isNumber())
			continue;

		messegeInTelegram = "";
		ipFromDbTelegram = "";
		portFromDbTelegram = "";
		currentNeed = false;
		vecNeed = false;
		relayCounterOn = false;
		relayCounterOff = false;
		dailyArchiveBool = false;
		testConnect = false;
		testConnectIpPort = false;
		vecFromIpPort = false;

		emit sendMessageRequested(message->chat->id, "Некорректный символ в серийном номере");
		return;
	}

	counterForSlesh = 0;

	QScopedPointer<DbTelegramExport>forQuery(new DbTelegramExport);

	if (testConnectIpPort || (vecFromIpPort && vecNeed))
		messegeInTelegram = messegeInTelegram.sliced(1);
	else
	{
		if (currentNeed || vecNeed || relayCounterOn || relayCounterOff || testConnect)
		{
			messegeInTelegram = messegeInTelegram.sliced(1);
			forQuery->setAny(messegeInTelegram);
		}
		else
			forQuery->setAny(messegeInTelegram);

		forQuery->queryDbResult(forQuery->getAny());
	}

	if ((testConnectIpPort || testConnect) && (messegeInTelegram != ""))
	{
		bool portBool = false;

		QString temp = (testConnect == true ? forQuery->getIpForTcp() : messegeInTelegram);

		temp.trimmed();
		temp.remove(QRegularExpression("[\\r\\n]")); // убираем возможный Enter из адреса хоста

		for (auto& val : temp)
		{
			if (val == ':')
			{
				portBool = true;
				continue;
			}

			if (!portBool)
				ipFromDbTelegram += val;
			else
				portFromDbTelegram += val;
		}

		QRegularExpression strPattern(QString(R"([0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,3}\:[0-9]{2,5})"));

		QRegularExpressionMatch matchReg = strPattern.match(temp);

		if (!matchReg.hasMatch())
			ipFromDbTelegram = "";

		if (ipFromDbTelegram != "")
		{
			serialStringForProtocolinTelegram.push_front('%');

			if (resultMassive.find(message->chat->id) != resultMassive.constEnd())
			{
				delete resultMassive.find(message->chat->id).value();
				resultMassive.find(message->chat->id).value() = nullptr;
				resultMassive.find(message->chat->id).value() = new TcpClientForTelegram(serialStringForProtocolinTelegram);
				resultMassive.find(message->chat->id).value()->setKey(message->chat->id);
				resultMassive.find(message->chat->id).value()->setResultString(messegeInTelegram);

				QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageReceived(int64_t)), this, SLOT(setIntervalAfterGetString(int64_t))); // connect для автовывода сообщения в чат после опроса текущих
				QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageError()), this, SLOT(setStopForVector())); // сигнал с ошибкой чтобы не выводить векторную диаграмму
			}
			else
			{
				resultMassive.insert(message->chat->id, new TcpClientForTelegram(serialStringForProtocolinTelegram));
				resultMassive.find(message->chat->id).value()->setKey(message->chat->id);
				resultMassive.find(message->chat->id).value()->setResultString(messegeInTelegram);

				QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageReceived(int64_t)), this, SLOT(setIntervalAfterGetString(int64_t)));  // connect для автовывода сообщения в чат после опроса текущих
				QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageError()), this, SLOT(setStopForVector())); // сигнал с ошибкой чтобы не выводить векторную диаграмму
			}

			emit sendMessageRequested(message->chat->id, "Началась попытка проверить TCP(" + ipFromDbTelegram.toStdString() + ":" + portFromDbTelegram.toStdString() + ") подключение " + (testConnectIpPort == true ? "" : ("к устройству " + forQuery->getAny().toStdString())) + ". Спустя минуту вы получите сообщение");

			resultMassive.find(message->chat->id).value()->startToConnect(ipFromDbTelegram, portFromDbTelegram);
		}
		else
		{
			if (testConnect)
				emit sendMessageRequested(message->chat->id, "Не найден IP адрес для этого устройства. Проверьте серийный номер и повторите");
			else
				emit sendMessageRequested(message->chat->id, "Некорректный формат для адреса хоста. Проверьте адрес хоста и повторите");
		}
	}


	if ((currentNeed || vecNeed) && (messegeInTelegram != ""))
	{
		if (!vecFromIpPort)
		{
			for (auto& val : forQuery->getIpForTcp())
			{
				if (val == ':') break;
				ipFromDbTelegram += val;
			}
		}
		else
		{
			for (auto& val : messegeInTelegram)
			{
				if (val == ':') break;
				ipFromDbTelegram += val;
			}
		}

		if (ipFromDbTelegram != "")
		{
			if (!vecFromIpPort)
			{
				int count = 0;
				serialStringForProtocolinTelegram = "";

				for (auto& val : messegeInTelegram)
				{
					if (count == 3) break;
					serialStringForProtocolinTelegram += val;
					++count;
				}

				if (vecNeed)
				{
					serialStringForProtocolinTelegram.push_front('*');
				}
			}
			else
			{
				serialStringForProtocolinTelegram = "*106";
			}

			if (numberList.indexOf(serialStringForProtocolinTelegram) >= 0)
			{
				if (resultMassive.find(message->chat->id) != resultMassive.constEnd())
				{
					delete resultMassive.find(message->chat->id).value();
					resultMassive.find(message->chat->id).value() = nullptr;
					resultMassive.find(message->chat->id).value() = new TcpClientForTelegram(serialStringForProtocolinTelegram);
					resultMassive.find(message->chat->id).value()->setKey(message->chat->id);
					resultMassive.find(message->chat->id).value()->setResultString(messegeInTelegram);

					QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageReceived(int64_t)), this, SLOT(setIntervalAfterGetString(int64_t))); // connect для автовывода сообщения в чат после опроса текущих
					QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageError()), this, SLOT(setStopForVector())); // сигнал с ошибкой чтобы не выводить векторную диаграмму
				}
				else
				{
					resultMassive.insert(message->chat->id, new TcpClientForTelegram(serialStringForProtocolinTelegram));
					resultMassive.find(message->chat->id).value()->setKey(message->chat->id);
					resultMassive.find(message->chat->id).value()->setResultString(messegeInTelegram);

					QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageReceived(int64_t)), this, SLOT(setIntervalAfterGetString(int64_t)));  // connect для автовывода сообщения в чат после опроса текущих
					QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageError()), this, SLOT(setStopForVector())); // сигнал с ошибкой чтобы не выводить векторную диаграмму
				}

				if (currentNeed)
					emit sendMessageRequested(message->chat->id, "Началась попытка получения текущих параметров сети и энергий для устройства " + forQuery->getAny().toStdString() + ". Спустя 2-3 минуты вы поулчите сообщение. Также вы можете получить собранные значения отправив: /result. Повторите, если необходимо.");
				else
					emit sendMessageRequested(message->chat->id, "Началась попытка получения векторной диаграммы, серийного номера и версии ПО для устройства " + forQuery->getAny().toStdString() + ". Спустя 1-2 минуты вы поулчите сообщение. Также вы можете получить собранные значения отправив: /result. Повторите, если необходимо.");

				resultMassive.find(message->chat->id).value()->startToConnect(ipFromDbTelegram);
			}
			else
				emit sendMessageRequested(message->chat->id, "#1 - некорректное устройство для этой команды");
		}
		else
			emit sendMessageRequested(message->chat->id, "Не найден IP адрес для этого устройства. Проверьте серийный номер и повторите");
	}


	if ((relayCounterOn || relayCounterOff) && (messegeInTelegram != ""))
	{
		for (auto& val : forQuery->getIpForTcp())
		{
			if (val == ':') break;
			ipFromDbTelegram += val;
		}

		if (ipFromDbTelegram != "")
		{
			int count = 0;
			serialStringForProtocolinTelegram = "";

			for (auto& val : messegeInTelegram)
			{
				if (count == 3)
				{
					if (relayCounterOn)
						serialStringForProtocolinTelegram.push_front('_');
					else
						serialStringForProtocolinTelegram.push_front('>');
					break;
				}
				serialStringForProtocolinTelegram += val;
				++count;
			}

			if (numberList.indexOf(serialStringForProtocolinTelegram) >= 0)
			{
				if (resultMassive.find(message->chat->id) != resultMassive.constEnd())
				{
					delete resultMassive.find(message->chat->id).value();
					resultMassive.find(message->chat->id).value() = nullptr;
					resultMassive.find(message->chat->id).value() = new TcpClientForTelegram(serialStringForProtocolinTelegram);
					resultMassive.find(message->chat->id).value()->setKey(message->chat->id);
					resultMassive.find(message->chat->id).value()->setResultString(messegeInTelegram);

					QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageReceived(int64_t)), this, SLOT(setIntervalAfterGetString(int64_t))); // connect для автовывода сообщения в чат после опроса текущих
					QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageError()), this, SLOT(setStopForVector())); // сигнал с ошибкой чтобы не выводить векторную диаграмму
				}
				else
				{
					resultMassive.insert(message->chat->id, new TcpClientForTelegram(serialStringForProtocolinTelegram));
					resultMassive.find(message->chat->id).value()->setKey(message->chat->id);
					resultMassive.find(message->chat->id).value()->setResultString(messegeInTelegram);

					QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageReceived(int64_t)), this, SLOT(setIntervalAfterGetString(int64_t)));  // connect для автовывода сообщения в чат после опроса текущих
					QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageError()), this, SLOT(setStopForVector())); // сигнал с ошибкой чтобы не выводить векторную диаграмму
				}

				if (relayCounterOn)
					emit sendMessageRequested(message->chat->id, "Началась попытка включения реле для устройства " + forQuery->getAny().toStdString() + ". Спустя 1 минуту вы поулчите сообщение");
				else
					emit sendMessageRequested(message->chat->id, "Началась попытка отключения реле для устройства " + forQuery->getAny().toStdString() + ". Спустя 1 минуту вы поулчите сообщение");

				resultMassive.find(message->chat->id).value()->startToConnect(ipFromDbTelegram);
			}
			else
				emit sendMessageRequested(message->chat->id, "#2 - некорректное устройство для этой команды");
		}
		else
			emit sendMessageRequested(message->chat->id, "Не найден IP адрес для этого устройства. Проверьте серийный номер и повторите");
	}


	if ((dailyArchiveBool) && (messegeInTelegram != ""))
	{
		for (auto& val : forQuery->getIpForTcp())
		{
			if (val == ':') break;
			ipFromDbTelegram += val;
		}

		if (ipFromDbTelegram != "")
		{
			int count = 0;
			serialStringForProtocolinTelegram = "";

			for (auto& val : messegeInTelegram)
			{
				if (count == 3)
				{
					serialStringForProtocolinTelegram.push_front("]");
					break;
				}
				serialStringForProtocolinTelegram += val;
				++count;
			}

			if (numberList.indexOf(serialStringForProtocolinTelegram) >= 0)
			{
				if (resultMassive.find(message->chat->id) != resultMassive.constEnd())
				{
					delete resultMassive.find(message->chat->id).value();
					resultMassive.find(message->chat->id).value() = nullptr;
					resultMassive.find(message->chat->id).value() = new TcpClientForTelegram(serialStringForProtocolinTelegram);
					resultMassive.find(message->chat->id).value()->setKey(message->chat->id);
					resultMassive.find(message->chat->id).value()->setResultString(messegeInTelegram);

					QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageReceived(int64_t)), this, SLOT(setIntervalAfterGetString(int64_t))); // connect для автовывода сообщения в чат после опроса текущих
					QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageError()), this, SLOT(setStopForVector())); // сигнал с ошибкой чтобы не выводить векторную диаграмму
				}
				else
				{
					resultMassive.insert(message->chat->id, new TcpClientForTelegram(serialStringForProtocolinTelegram));
					resultMassive.find(message->chat->id).value()->setKey(message->chat->id);
					resultMassive.find(message->chat->id).value()->setResultString(messegeInTelegram);

					QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageReceived(int64_t)), this, SLOT(setIntervalAfterGetString(int64_t)));  // connect для автовывода сообщения в чат после опроса текущих
					QObject::connect(resultMassive.find(message->chat->id).value(), SIGNAL(messageError()), this, SLOT(setStopForVector())); // сигнал с ошибкой чтобы не выводить векторную диаграмму
				}

				if (dailyArchiveBool)
				{
					if (dailyArchiveString != "00")
						emit sendMessageRequested(message->chat->id, "Началась попытка получения суточного архива " + dailyArchiveString.toStdString() + " для устройства " + forQuery->getAny().toStdString() + ". Спустя 1 минуту вы поулчите сообщение. Также вы можете получить собранные значения отправив: /result. Повторите, если необходимо.");
					else
						emit sendMessageRequested(message->chat->id, "Началась попытка получения текущих показаний для устройства " + forQuery->getAny().toStdString() + ". Спустя 1 минуту вы поулчите сообщение. Также вы можете получить собранные значения отправив: /result. Повторите, если необходимо.");

					resultMassive.find(message->chat->id).value()->setDailyArchive(dailyArchiveString);
					resultMassive.find(message->chat->id).value()->startToConnect(ipFromDbTelegram);
				}
				else
					emit sendMessageRequested(message->chat->id, "#3 - некорректное устройство для этой команды");
			}
			else
				emit sendMessageRequested(message->chat->id, "Не найден IP адрес для этого устройства. Проверьте серийный номер и повторите");
		}
	}

	// Если нет активных специальных булквых то просто выводим данные из БД
	if (!currentNeed && !relayCounterOn && !relayCounterOff && !vecNeed && !dailyArchiveBool && !testConnect && !testConnectIpPort)
		emit sendMessageRequested(message->chat->id, "Ваше сообщение: " + forQuery->getAny().toStdString() + "\n" + forQuery->getResult().toStdString());

	currentNeed = false;
	relayCounterOn = false;
	relayCounterOff = false;
	vecNeed = false;
	dailyArchiveBool = false;
	testConnect = false;
	testConnectIpPort = false;
	vecFromIpPort = false;

	messegeInTelegram = "";
	ipFromDbTelegram = "";
	portFromDbTelegram = "";

	if (message->text._Starts_with("/start")) {
		return;
	}
}