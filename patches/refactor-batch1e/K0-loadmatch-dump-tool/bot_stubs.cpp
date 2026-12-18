#include "botmanager.h"

#include <QJsonObject>

// loadMatch 只在 BotManager 已存在时补充直播玩家名。
// 离线档案没有直播机器人，桩返回空，避免拉起真正的线程池。

static const QVector<QPointer<Bot>> kNoBots;

BotManager *BotManager::instance()
{
    return nullptr;
}

const QVector<QPointer<Bot>> &BotManager::getAllBots() const
{
    return kNoBots;
}

QPointer<Bot> BotManager::getBotByBotUserName(const QString &userName, const bool onlyOccupied)
{
    Q_UNUSED(userName);
    Q_UNUSED(onlyOccupied);
    return QPointer<Bot>();
}

bool Client::isLiveMatchActive() const
{
    return false;
}

QString Client::currentMatchId() const
{
    return QString();
}

QJsonObject Client::buildLiveMatchJsonObject(quint8 pid, bool includeActions) const
{
    Q_UNUSED(pid);
    Q_UNUSED(includeActions);
    return QJsonObject();
}

QMap<int, QString> Client::getDotaPlayerNameMap() const
{
    return QMap<int, QString>();
}

QList<quint8> Client::liveMatchPlayerPids() const
{
    return QList<quint8>();
}
