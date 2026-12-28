#pragma once
#include <QtCore>
#include <QtNetwork>
#include <QtSql>
#include <optional>
#include "default_sources.h"

struct Config {
    QStringList m3uUrls = defaultM3uUrls();
    QStringList epgUrls = defaultEpgUrls();
    bool hide = true;
    bool previewMuted = false;
    int previewVolume = 50;
    QString timeZone = "America/Toronto";   // "auto" or IANA zone / UTC offset id
    QString language = "auto";   // "auto", "fr", "en"
    QString recordingDir;        // empty => defaultRecordingDir()
};

struct Channel {
    QString id, name, tvg, logo, category, url, agent, referer, source, epg;
    bool favorite = false;
    int failures = 0;
    qint64 failedAt = 0;
    QString country;
    QString language;
    bool active = true;
};

struct Program {
    qint64 start = 0, end = 0;
    QString title;
    QString description;
};

struct Alias { QString source, id, normalized; };
struct Status { QString type; qint64 success = 0; QString error; };
using Programs = QList<Program>;

QString normalize(QString value);
QString searchFold(QString value);
QString canonicalUrl(const QString& raw);
QStringList deduplicateUrls(const QStringList& urls);
QString canonicalChannelName(const QString& name);
int channelQualityScore(const Channel& c);
QList<Channel> deduplicateChannels(const QList<Channel>& channels);

enum class StreamVerdict { Ok, Dead, Unreachable };
StreamVerdict classifyStreamResponse(int httpStatus, const QByteArray& body, const QString& contentType, QString* reason = nullptr);
bool isHlsResponse(const QByteArray& body, const QString& contentType, QString* reason = nullptr);
QString hlsFirstUri(const QByteArray& body, const QUrl& baseUrl);
QString resolveHighestHlsVariant(const QByteArray& body, const QUrl& baseUrl, bool* isMaster = nullptr, bool* hasSeparateAudio = nullptr);
QString resolvePlayableHlsUrl(const QString& url, const QString& userAgent, const QString& referer, int timeoutMs = 1500);
constexpr qint64 HEALTH_RETRY_BASE_SEC = 24LL * 60 * 60;
constexpr qint64 HEALTH_RETRY_MAX_SEC = 7LL * 24 * 60 * 60;
qint64 healthRetryDelaySec(int failures);
bool healthRetryDue(const Channel& channel, qint64 nowSec);

struct BackupData {
    Config config;
    QList<Channel> channels;
};
QString encodeBackup(const Config& config, const QList<Channel>& channels);
BackupData decodeBackup(const QString& text);

struct StorageVolume {
    QString name;
    QString rootPath;
    qint64 bytesAvailable = 0;
    qint64 bytesTotal = 0;
    bool isRoot = false;
};
QString defaultRecordingDir();
QString defaultTimeshiftDir();
QList<StorageVolume> availableStorageVolumes();
QString formatByteSize(qint64 bytes);
QString formatDurationHms(qint64 totalSeconds);
QString sanitizeFileComponent(const QString& raw, int maxLen = 64);
QString buildRecordingFilePath(const QString& dirPath, const QString& channelName, const QString& programTitle = {}, const QDateTime& timestamp = QDateTime::currentDateTime());
bool prepareWritableDirectory(const QString& dirPath, QString* error = nullptr, qint64* availableBytes = nullptr);

QList<Channel> parseM3u(QIODevice& dev, const QUrl& base);
QList<Channel> mergePlaylist(const QList<Channel>& fresh, const QList<Channel>& old);
std::optional<Alias> matchEpg(const Channel&, const QList<Alias>&, const QStringList&);
qint64 xmlTime(const QString&);

class Store {
    QSqlDatabase db;
    QString connection;
public:
    explicit Store(const QString& path);
    ~Store();
    Store(const Store&) = delete;
    void exec(const QString&, const QVariantList& params = {});
    QSqlQuery query(const QString&, const QVariantList& params = {});
    QList<Channel> channels(bool all = false);
    Programs programs(const Channel&, qint64 from, qint64 to);
    QList<Status> statuses();
    void replacePlaylist(const QList<Channel>&, const QStringList& sources, const QString& note = {});
    void ingestEpg(QIODevice&, const QString& source, const QStringList& priority, qint64 now);
    void ingestEpgFile(const QString& path, const QString& source, const QStringList& priority, qint64 now);
    void associate(const QStringList& sources);
    void removeUnconfigured(const QStringList&);
    void favorite(const QString&);
    void fail(const Channel&);
    void markDead(const Channel&);
    void healthy(const Channel&);
    int hiddenCount();
    void resetHealth();
    void applyBackupState(const QList<Channel>& rows);
    void status(const QString&, bool, const QString& error = {});
};

class Synchronizer : public QObject {
    Q_OBJECT
    QString path;
public:
    explicit Synchronizer(QString p) : path(std::move(p)) {}
public slots:
    void synchronize(Config config, bool playlist, bool epg, bool health = false);
signals:
    void finished(QString message);
};

Q_DECLARE_METATYPE(Config)
