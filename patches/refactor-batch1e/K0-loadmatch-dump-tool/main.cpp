#include "matchstatsprovider.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QTextStream>
#include <QVariant>

#include <cstdio>
#include <cmath>

static QString formatDouble(double value)
{
    if (!std::isfinite(value)) {
        if (std::isnan(value)) return QStringLiteral("null");
        return value > 0 ? QStringLiteral("1e999") : QStringLiteral("-1e999");
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.9g", value);
    return QString::fromLatin1(buf);
}

static QString jsonEscape(const QString &text)
{
    QString out;
    out.reserve(text.size() + 8);
    for (QChar ch : text) {
        const ushort u = ch.unicode();
        switch (u) {
        case '"': out += QStringLiteral("\\\""); break;
        case '\\': out += QStringLiteral("\\\\"); break;
        case '\b': out += QStringLiteral("\\b"); break;
        case '\f': out += QStringLiteral("\\f"); break;
        case '\n': out += QStringLiteral("\\n"); break;
        case '\r': out += QStringLiteral("\\r"); break;
        case '\t': out += QStringLiteral("\\t"); break;
        default:
            if (u < 0x20) {
                out += QStringLiteral("\\u%1").arg(u, 4, 16, QLatin1Char('0'));
            } else {
                out += ch;
            }
            break;
        }
    }
    return out;
}

static QString canonVariant(const QVariant &value);

static QString canonList(const QVariantList &list)
{
    QString out = QStringLiteral("[");
    for (int i = 0; i < list.size(); ++i) {
        if (i) out += QLatin1Char(',');
        out += canonVariant(list.at(i));
    }
    out += QLatin1Char(']');
    return out;
}

static QString canonMap(const QVariantMap &map)
{
    QStringList keys = map.keys();
    keys.sort(Qt::CaseSensitive);
    QString out = QStringLiteral("{");
    for (int i = 0; i < keys.size(); ++i) {
        if (i) out += QLatin1Char(',');
        out += QLatin1Char('"');
        out += jsonEscape(keys.at(i));
        out += QStringLiteral("\":");
        out += canonVariant(map.value(keys.at(i)));
    }
    out += QLatin1Char('}');
    return out;
}

static QString canonVariant(const QVariant &value)
{
    if (!value.isValid() || value.isNull())
        return QStringLiteral("null");

    switch (value.userType()) {
    case QMetaType::Bool:
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::Long:
    case QMetaType::ULong:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
        return QString::number(value.toLongLong());
    case QMetaType::Float:
    case QMetaType::Double: {
        const double number = value.toDouble();
        return formatDouble(number);
    }
    case QMetaType::QString:
        return QLatin1Char('"') + jsonEscape(value.toString()) + QLatin1Char('"');
    case QMetaType::QStringList: {
        QVariantList items;
        const QStringList strings = value.toStringList();
        for (const QString &text : strings)
            items.append(text);
        return canonList(items);
    }
    case QMetaType::QVariantList:
        return canonList(value.toList());
    case QMetaType::QVariantMap:
        return canonMap(value.toMap());
    default:
        break;
    }

    if (value.canConvert<QVariantMap>() && value.userType() == QMetaType::QVariantMap)
        return canonMap(value.toMap());
    if (value.canConvert<QVariantList>() && (value.type() == QVariant::List || value.userType() == QMetaType::QVariantList))
        return canonList(value.toList());
    if (value.type() == QVariant::Map)
        return canonMap(value.toMap());
    if (value.type() == QVariant::List)
        return canonList(value.toList());
    if (value.type() == QVariant::String)
        return QLatin1Char('"') + jsonEscape(value.toString()) + QLatin1Char('"');
    if (value.type() == QVariant::Double)
        return formatDouble(value.toDouble());
    if (value.type() == QVariant::Bool)
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    if (value.canConvert<qlonglong>() && value.type() != QVariant::Double && value.type() != QVariant::String)
        return QString::number(value.toLongLong());
    return QLatin1Char('"') + jsonEscape(value.toString()) + QLatin1Char('"');
}

static QString sha256Of(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (argc != 3) {
        QTextStream(stderr) << QStringLiteral("用法: loadmatch_dump <样本目录> <输出目录>\n");
        return 2;
    }

    const QString sampleDir = QDir(QString::fromLocal8Bit(argv[1])).absolutePath();
    const QString outDirPath = QDir(QString::fromLocal8Bit(argv[2])).absolutePath();
    QDir().mkpath(outDirPath);

    MatchStatsProvider provider;
    provider.setBaseDir(sampleDir);

    QStringList files;
    QDirIterator it(sampleDir, QStringList() << QStringLiteral("match_*.dat"), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
        files << it.next();
    files.sort(Qt::CaseSensitive);

    QFile indexFile(QDir(outDirPath).filePath(QStringLiteral("index.txt")));
    if (!indexFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QTextStream(stderr) << QStringLiteral("无法写入 index.txt\n");
        return 1;
    }
    QTextStream index(&indexFile);
    index.setCodec("UTF-8");
    index.setGenerateByteOrderMark(false);

    int failed = 0;
    for (const QString &path : files) {
        const QVariantMap result = provider.loadMatch(path);
        const QByteArray json = canonMap(result).toUtf8();
        const QString baseName = QFileInfo(path).fileName();
        const QString outName = baseName + QStringLiteral(".json");
        QFile out(QDir(outDirPath).filePath(outName));
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QTextStream(stderr) << QStringLiteral("无法写入 ") << outName << QLatin1Char('\n');
            return 1;
        }
        out.write(json);
        out.write("\n");
        if (result.contains(QStringLiteral("error")))
            ++failed;
        index << baseName << QLatin1Char(' ') << sha256Of(json) << QLatin1Char('\n');
    }
    index.flush();
    QTextStream(stdout) << QStringLiteral("files=%1 errors=%2\n").arg(files.size()).arg(failed);
    return failed == files.size() && !files.isEmpty() ? 1 : 0;
}
