#include "core.h"
#include <zlib.h>
#include <stdexcept>
#include <algorithm>
#include <limits>
#include <memory>
#include <vector>
#include <functional>
#include <QPointer>
#include <QSslSocket>
#include <QTcpSocket>
#include <QSslConfiguration>
#include <QThread>
#include <atomic>
#include <QFileDevice>
#include <QStorageInfo>
#include <QStandardPaths>
#include <QTemporaryFile>

static void require(bool ok, const QString& msg) { if (!ok) throw std::runtime_error(msg.toStdString()); }
static QString hash(const QString& s) { return QString::fromLatin1(QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Sha256).toHex()); }

QString normalize(QString s) {
    s = s.normalized(QString::NormalizationForm_D).toLower();
    s.remove(QRegularExpression("\\p{M}+"));
    s.replace(QRegularExpression("[^\\p{L}\\p{N}]+"), " ");
    s = s.trimmed();
    s.remove(QRegularExpression("(?:^|\\s+)(?:hd|fhd|uhd|4k|ca|fr|qc)(?:\\s+(?:hd|fhd|uhd|4k|ca|fr|qc))*$"));
    return s.simplified();
}

QString searchFold(QString s) {
    s = s.normalized(QString::NormalizationForm_D).toLower();
    s.remove(QRegularExpression("\\p{M}+"));
    return s.simplified();
}

QString canonicalUrl(const QString& raw) {
    QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) return {};
    QUrl u(trimmed);
    if (!u.isValid() || u.scheme().isEmpty() || u.host().isEmpty()) return trimmed;
    QString scheme = u.scheme().toLower();
    QString host = u.host().toLower();
    int port = u.port(-1);
    if ((scheme == "http" && port == 80) || (scheme == "https" && port == 443)) port = -1;
    QString path = u.path(QUrl::FullyEncoded);
    if (path == "/") path.clear();
    QString query = u.hasQuery() ? ("?" + u.query(QUrl::FullyEncoded)) : QString();
    QString portPart = port > 0 ? (":" + QString::number(port)) : QString();
    return scheme + "://" + host + portPart + path + query;
}

QStringList deduplicateUrls(const QStringList& urls) {
    QSet<QString> seen;
    QStringList out;
    for (const auto& raw : urls) {
        QString t = raw.trimmed();
        if (t.isEmpty()) continue;
        QString key = canonicalUrl(t);
        if (!seen.contains(key)) {
            seen.insert(key);
            out << t;
        }
    }
    return out;
}

QString canonicalChannelName(const QString& name) {
    QString stripped = name;
    stripped.remove(QRegularExpression(R"(\[[^\]]*]|\([^)]*\))"));
    QString base = normalize(stripped);
    base.remove(QRegularExpression(R"((?:^|\s+)(?:hd|fhd|uhd|4k|sd|1080p|720p|480p|ca|us|usa|fr|qc|uk|en|tv)(?:\s+(?:hd|fhd|uhd|4k|sd|1080p|720p|480p|ca|us|usa|fr|qc|uk|en|tv))*$)"));
    return base.simplified();
}

int channelQualityScore(const Channel& c) {
    int score = 0;
    QString lower = c.name.toLower();
    if (lower.contains("2160p") || lower.contains("4k") || lower.contains("uhd")) score += 40;
    else if (lower.contains("1080p") || lower.contains("fhd")) score += 30;
    else if (lower.contains("720p") || lower.contains(QRegularExpression("\\bhd\\b"))) score += 20;
    else if (lower.contains("480p") || lower.contains("360p") || lower.contains(QRegularExpression("\\bsd\\b"))) score += 5;
    else score += 15;
    if (c.url.startsWith("https://", Qt::CaseInsensitive)) score += 10;
    if (!c.tvg.isEmpty()) score += 8;
    if (!c.logo.isEmpty()) score += 5;
    if (!c.category.isEmpty() && c.category != "Autres") score += 3;
    if (lower.contains("geo-blocked")) score -= 25;
    if (lower.contains("not 24/7")) score -= 15;
    return score;
}

static Channel mergePair(const Channel& a, const Channel& b) {
    const Channel& primary = channelQualityScore(a) >= channelQualityScore(b) ? a : b;
    const Channel& secondary = channelQualityScore(a) >= channelQualityScore(b) ? b : a;
    Channel out = primary;
    if (out.tvg.isEmpty()) out.tvg = secondary.tvg;
    if (out.logo.isEmpty()) out.logo = secondary.logo;
    if (out.category.isEmpty() || out.category == "Autres") if (!secondary.category.isEmpty()) out.category = secondary.category;
    if (out.country.isEmpty() || out.country == "Autres") if (!secondary.country.isEmpty()) out.country = secondary.country;
    if (out.language.isEmpty() || out.language == "Autres") if (!secondary.language.isEmpty()) out.language = secondary.language;
    if (out.agent.isEmpty()) out.agent = secondary.agent;
    if (out.referer.isEmpty()) out.referer = secondary.referer;
    return out;
}

QList<Channel> deduplicateChannels(const QList<Channel>& channels) {
    if (channels.size() <= 1) return channels;

    // Passe 1 : URL de flux canonique
    QList<Channel> afterUrl;
    QHash<QString, int> urlIdx;
    for (const auto& ch : channels) {
        QString key = canonicalUrl(ch.url);
        auto it = urlIdx.find(key);
        if (it == urlIdx.end()) {
            urlIdx.insert(key, afterUrl.size());
            afterUrl.append(ch);
        } else {
            afterUrl[it.value()] = mergePair(afterUrl[it.value()], ch);
        }
    }

    // Passe 2 : tvg-id (insensible à la casse)
    QList<Channel> afterTvg;
    QHash<QString, int> tvgIdx;
    for (const auto& ch : afterUrl) {
        QString key = ch.tvg.trimmed().toLower();
        if (key.isEmpty()) {
            afterTvg.append(ch);
        } else {
            auto it = tvgIdx.find(key);
            if (it == tvgIdx.end()) {
                tvgIdx.insert(key, afterTvg.size());
                afterTvg.append(ch);
            } else {
                afterTvg[it.value()] = mergePair(afterTvg[it.value()], ch);
            }
        }
    }

    // Passe 3 : nom canonique normalisé
    QList<Channel> finalList;
    QHash<QString, int> nameIdx;
    for (const auto& ch : afterTvg) {
        QString key = canonicalChannelName(ch.name);
        if (key.isEmpty()) {
            finalList.append(ch);
        } else {
            auto it = nameIdx.find(key);
            if (it == nameIdx.end()) {
                nameIdx.insert(key, finalList.size());
                finalList.append(ch);
            } else {
                finalList[it.value()] = mergePair(finalList[it.value()], ch);
            }
        }
    }
    return finalList;
}

static QString inferCountry(const QString& attrCountry, const QString& tvgId, const QString& baseUrl) {
    static const QHash<QString, QString> names = {
        {"ca", "Canada"}, {"us", "États-Unis"}, {"fr", "France"}, {"uk", "Royaume-Uni"},
        {"gb", "Royaume-Uni"}, {"be", "Belgique"}, {"ch", "Suisse"}, {"de", "Allemagne"},
        {"es", "Espagne"}, {"it", "Italie"}, {"au", "Australie"}, {"nz", "Nouvelle-Zélande"},
        {"ie", "Irlande"}, {"mx", "Mexique"}, {"br", "Brésil"}, {"jp", "Japon"},
        {"in", "Inde"}, {"ma", "Maroc"}, {"dz", "Algérie"}, {"tn", "Tunisie"},
        {"lu", "Luxembourg"}, {"mc", "Monaco"}, {"ht", "Haïti"}
    };
    QString clean = attrCountry.section(';', 0, 0).section(',', 0, 0).trimmed();
    if (!clean.isEmpty()) return names.value(clean.toLower(), clean);
    QString idBase = tvgId.section('@', 0, 0).toLower();
    int dot = idBase.lastIndexOf('.');
    if (dot >= 0) {
        QString code = idBase.mid(dot + 1);
        if (names.contains(code)) return names.value(code);
    }
    QString lowerUrl = baseUrl.toLower();
    for (const auto& pat : {R"(/countries/([a-z]{2})\.m3u)", R"(/subdivisions/([a-z]{2})-[a-z0-9]+\.m3u)", R"(/cities/([a-z]{2})[a-z0-9]+\.m3u)"}) {
        auto m = QRegularExpression(pat).match(lowerUrl);
        if (m.hasMatch()) {
            QString code = m.captured(1);
            return names.value(code, code.toUpper());
        }
    }
    return "Autres";
}

static QString inferLanguage(const QString& attrLang, const QString& country, const QString& baseUrl, const QString& name) {
    static const QHash<QString, QString> langs = {
        {"fra", "Français"}, {"fre", "Français"}, {"fr", "Français"}, {"french", "Français"}, {"français", "Français"},
        {"eng", "Anglais"}, {"en", "Anglais"}, {"english", "Anglais"}, {"anglais", "Anglais"},
        {"spa", "Espagnol"}, {"es", "Espagnol"}, {"spanish", "Espagnol"},
        {"deu", "Allemand"}, {"ger", "Allemand"}, {"de", "Allemand"},
        {"ita", "Italien"}, {"it", "Italien"}, {"por", "Portugais"}, {"pt", "Portugais"},
        {"ara", "Arabe"}, {"ar", "Arabe"}
    };
    static const QStringList qcCities = {"camtr", "caque", "carim", "casag", "casbr", "catrr"};
    QString clean = attrLang.section(';', 0, 0).section(',', 0, 0).trimmed();
    if (!clean.isEmpty()) return langs.value(clean.toLower(), clean);
    QString lowerUrl = baseUrl.toLower();
    auto m = QRegularExpression(R"(/languages/([a-z]{2,3})\.m3u)").match(lowerUrl);
    if (m.hasMatch()) {
        QString code = m.captured(1);
        return langs.value(code, code.toUpper());
    }
    if (lowerUrl.contains("/subdivisions/ca-qc.m3u")) return "Français";
    for (const auto& c : qcCities) if (lowerUrl.contains("/cities/" + c + ".m3u")) return "Français";
    QString lowerName = name.toLower();
    if (lowerName.contains("québec") || lowerName.contains("quebec") || lowerName.contains("radio-canada") ||
        lowerName.contains("tva ") || lowerName.contains("noovo") || lowerName.contains("ici ")) return "Français";
    if (country == "France" || country == "Belgique" || country == "Suisse" || country == "Luxembourg" || country == "Monaco" || country == "Haïti") return "Français";
    if (country == "États-Unis" || country == "Royaume-Uni" || country == "Australie" || country == "Nouvelle-Zélande" || country == "Irlande" || country == "Canada") return "Anglais";
    return "Autres";
}

static QString identity(const Channel& c) { return c.tvg + QChar(0) + c.name + QChar(0) + c.category; }

QList<Channel> parseM3u(QIODevice& dev, const QUrl& base) {
    QTextStream lines(&dev);
    QList<Channel> out;
    QHash<QString, int> counts;
    QSet<QString> seen;
    QHash<QString, QString> f;
    QString name, agent, ref;
    bool header = false, pending = false;
    QRegularExpression attr(R"re(([\w-]+)\s*=\s*(?:"([^"]*)"|([^\s,]+)))re");
    QString baseStr = base.toString();
    while (!lines.atEnd()) {
        auto l = lines.readLine().trimmed();
        if (l.startsWith(QChar(0xfeff))) l.remove(0, 1);
        if (l.startsWith("#EXTM3U")) header = true;
        else if (l.startsWith("#EXTINF:", Qt::CaseInsensitive)) {
            bool quoted = false;
            qsizetype comma = -1;
            for (qsizetype i = 0; i < l.size(); ++i) {
                if (l[i] == '"') quoted = !quoted;
                if (l[i] == ',' && !quoted) { comma = i; break; }
            }
            f.clear();
            auto it = attr.globalMatch(comma < 0 ? l : l.left(comma));
            while (it.hasNext()) {
                const auto m = it.next();
                f[m.captured(1).toLower()] = m.captured(2).isNull() ? m.captured(3) : m.captured(2);
            }
            name = comma < 0 ? QString() : l.mid(comma + 1).trimmed();
            agent.clear(); ref.clear(); pending = true;
        } else if (l.startsWith("#EXTVLCOPT:", Qt::CaseInsensitive)) {
            auto v = l.mid(11);
            auto k = v.section('=', 0, 0).toLower();
            auto val = v.mid(v.indexOf('=') + 1);
            if (!val.contains(QRegularExpression("[\\x00-\\x1f\\x7f]"))) {
                if (k == "http-user-agent") agent = val;
                else if (k == "http-referrer" || k == "http-referer") ref = val;
            }
        } else if (pending && !l.startsWith('#') && !l.isEmpty()) {
            pending = false;
            auto url = base.resolved(QUrl(l));
            if (!url.isValid() || url.host().isEmpty() || (url.scheme() != "http" && url.scheme() != "https")) continue;
            Channel c;
            c.name = name.isEmpty() ? f["tvg-name"] : name;
            if (c.name.isEmpty()) continue;
            c.tvg = f["tvg-id"];
            c.logo = f["tvg-logo"];
            QString cat = f["group-title"].section(';', 0, 0).trimmed();
            c.category = cat.isEmpty() ? "Autres" : cat;
            c.country = inferCountry(f["tvg-country"], c.tvg, baseStr);
            c.language = inferLanguage(f["tvg-language"], c.country, baseStr, c.name);
            c.url = url.toString(QUrl::FullyEncoded);
            c.agent = agent;
            c.referer = ref;
            auto key = identity(c), pair = key + QChar(0) + c.url;
            if (seen.contains(pair)) continue;
            seen.insert(pair);
            c.id = hash(key + QChar(0) + QString::number(counts[key]++));
            out.append(c);
        }
    }
    require(header && !out.isEmpty(), "Playlist M3U vide ou invalide");
    return out;
}

QList<Channel> mergePlaylist(const QList<Channel>& fresh, const QList<Channel>& old) {
    QList<Channel> out = fresh;
    QSet<QString> used, occupied;
    for (auto& c : old) occupied.insert(c.id);
    auto copy = [&](Channel& n, const Channel& o) {
        n.id = o.id; n.favorite = o.favorite;
        n.failures = n.url == o.url ? o.failures : 0;
        n.failedAt = n.url == o.url ? o.failedAt : 0;
        used.insert(o.id);
    };
    QSet<int> matched;
    for (int i = 0; i < out.size(); ++i)
        for (auto& o : old)
            if (!used.contains(o.id) && identity(out[i]) == identity(o) && out[i].url == o.url) {
                copy(out[i], o); matched.insert(i); break;
            }
    for (int i = 0; i < out.size(); ++i) if (!matched.contains(i)) {
        auto& c = out[i];
        const Channel* found = nullptr;
        for (auto& o : old) if (!used.contains(o.id) && identity(c) == identity(o)) { if (!found || o.id == c.id) found = &o; }
        if (found) copy(c, *found);
        else {
            QString root = c.id;
            int suffix = 0;
            while (occupied.contains(c.id)) c.id = hash(root + c.url + QString::number(suffix++));
            occupied.insert(c.id);
        }
    }
    return out;
}

static QString stripEpgId(const QString& id) {
    QString s = id.section('@', 0, 0).trimmed().toLower();
    s.remove(QRegularExpression(R"(\.(?:ca[0-9]*|us[0-9]*|fr[0-9]*|uk[0-9]*|gb[0-9]*)$)"));
    s.remove(QRegularExpression(R"((?:^|[.\s_-])(?:hd|sd|fhd|uhd|4k)(?=$|[.\s_-]))"));
    s.remove(QRegularExpression("[^a-z0-9]+"));
    return s;
}

static std::optional<Alias> pickBestAlias(QList<Alias> list, const QStringList& priority) {
    if (list.isEmpty()) return {};
    auto rank = [&](const QString& s) { auto i = priority.indexOf(s); return i < 0 ? std::numeric_limits<qsizetype>::max() : i; };
    std::sort(list.begin(), list.end(), [&](const Alias& a, const Alias& b) {
        auto ra = rank(a.source), rb = rank(b.source);
        if (ra != rb) return ra < rb;
        bool ahd = a.id.contains("hd", Qt::CaseInsensitive), bhd = b.id.contains("hd", Qt::CaseInsensitive);
        if (ahd != bhd) return ahd;
        if (a.id.size() != b.id.size()) return a.id.size() < b.id.size();
        return a.id < b.id;
    });
    return list.first();
}

// Index construit une seule fois par synchronisation : appariement en O(1) par chaîne.
struct EpgIndex {
    QHash<QString, QList<Alias>> byId, byBase, byNorm;
    QStringList priority;
    EpgIndex(const QList<Alias>& aliases, const QStringList& pr) : priority(pr) {
        for (const auto& a : aliases) {
            byId[a.id.toLower()] << a;
            auto base = stripEpgId(a.id);
            if (base.size() >= 3) byBase[base] << a;
            if (!a.normalized.isEmpty()) byNorm[a.normalized] << a;
        }
    }
    std::optional<Alias> match(const Channel& c) const {
        if (!c.tvg.isEmpty()) {
            if (auto m = pickBestAlias(byId.value(c.tvg.toLower()), priority)) return m;
            auto base = stripEpgId(c.tvg);
            if (base.size() >= 3) if (auto m = pickBestAlias(byBase.value(base), priority)) return m;
        }
        auto norm = normalize(c.name);
        if (!norm.isEmpty()) if (auto m = pickBestAlias(byNorm.value(norm), priority)) return m;
        auto canon = canonicalChannelName(c.name);
        if (!canon.isEmpty() && canon != norm) return pickBestAlias(byNorm.value(canon), priority);
        return {};
    }
};

std::optional<Alias> matchEpg(const Channel& c, const QList<Alias>& aliases, const QStringList& priority) {
    return EpgIndex(aliases, priority).match(c);
}

qint64 xmlTime(const QString& s) {
    auto parts = s.simplified().split(' ');
    if (parts.isEmpty() || parts[0].size() != 14) return 0;
    auto dt = QDateTime::fromString(parts[0], "yyyyMMddHHmmss");
    if (!dt.isValid()) return 0;
    int sec = 0;
    if (parts.size() > 1) {
        auto z = parts[1];
        if (!QRegularExpression("^[+-]\\d{4}$").match(z).hasMatch()) return 0;
        int h = z.mid(1, 2).toInt(), m = z.mid(3, 2).toInt();
        if (h > 23 || m > 59) return 0;
        sec = (h * 3600 + m * 60) * (z[0] == '-' ? -1 : 1);
    }
    QDateTime utc(dt.date(), dt.time(), QTimeZone(0));
    return utc.toSecsSinceEpoch() - sec;
}

static QString streamSampleText(const QByteArray& body, int maxBytes = 4096) {
    QString text = QString::fromUtf8(body.left(maxBytes));
    if (text.startsWith(QChar(0xFEFF))) text.remove(0, 1);
    return text.trimmed();
}

bool isHlsResponse(const QByteArray& body, const QString& contentType, QString* reason) {
    if (body.isEmpty()) return false;
    QString text = streamSampleText(body);
    bool hls = text.startsWith("#EXTM3U", Qt::CaseInsensitive) ||
        contentType.toLower().contains("mpegurl");
    if (!hls) return false;
    if (text.startsWith("#EXTM3U", Qt::CaseInsensitive)) {
        bool hasEntry = false;
        for (const auto& line : text.split(QRegularExpression("[\\r\\n]+"))) {
            auto trimmedLine = line.trimmed();
            if (!trimmedLine.isEmpty() && !trimmedLine.startsWith('#')) { hasEntry = true; break; }
        }
        if (!hasEntry) {
            if (reason) *reason = "Playlist HLS vide";
            return false;
        }
    }
    return true;
}

QString hlsFirstUri(const QByteArray& body, const QUrl& baseUrl) {
    QString text = streamSampleText(body, 32768);
    QUrl base = baseUrl;
    if (!base.isValid()) return {};
    for (const auto& raw : text.split(QRegularExpression("[\\r\\n]+"))) {
        QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith('#')) continue;
        QUrl resolved = base.resolved(QUrl(line));
        if (resolved.isValid() && !resolved.host().isEmpty() &&
            (resolved.scheme() == "http" || resolved.scheme() == "https")) {
            return resolved.toString(QUrl::FullyEncoded);
        }
        return {};
    }
    return {};
}

qint64 healthRetryDelaySec(int failures) {
    int steps = qBound(0, failures - 2, 10);
    qint64 delay = HEALTH_RETRY_BASE_SEC;
    for (int i = 0; i < steps && delay < HEALTH_RETRY_MAX_SEC; ++i) delay *= 2;
    return qMin(HEALTH_RETRY_MAX_SEC, delay);
}

bool healthRetryDue(const Channel& channel, qint64 nowSec) {
    if (channel.active || channel.failures < 2) return false;
    if (channel.failedAt <= 0) return true;
    return nowSec - channel.failedAt >= healthRetryDelaySec(channel.failures);
}

StreamVerdict classifyStreamResponse(int httpStatus, const QByteArray& body, const QString& contentType, QString* reason) {
    auto setReason = [&](const QString& r) { if (reason) *reason = r; };
    if (httpStatus >= 100 && (httpStatus < 200 || httpStatus >= 300)) {
        if (httpStatus == 408 || httpStatus == 429 || httpStatus >= 500) { setReason(QString("HTTP %1").arg(httpStatus)); return StreamVerdict::Unreachable; }
        setReason(QString("HTTP %1").arg(httpStatus)); return StreamVerdict::Dead;
    }
    if (body.isEmpty()) { setReason("Flux vide"); return StreamVerdict::Dead; }
    QString text = streamSampleText(body);
    QString lower = text.toLower();
    if (lower.startsWith("<!doctype html") || lower.startsWith("<html") ||
        lower.contains("<title>404") || lower.contains("page not found") ||
        (lower.contains("<body") && !lower.contains("#extm3u") && !lower.contains("<mpd"))) {
        setReason("Page HTML au lieu d'un flux"); return StreamVerdict::Dead;
    }
    if (lower.startsWith("#extm3u")) {
        bool hasEntry = false;
        for (const auto& line : text.split(QRegularExpression("[\\r\\n]+"))) {
            auto trimmedLine = line.trimmed();
            if (!trimmedLine.isEmpty() && !trimmedLine.startsWith('#')) { hasEntry = true; break; }
        }
        if (!hasEntry) { setReason("Playlist HLS vide"); return StreamVerdict::Dead; }
        return StreamVerdict::Ok;
    }
    if (lower.contains("<mpd")) return StreamVerdict::Ok;
    const auto u = [&](int i) { return i < body.size() ? static_cast<unsigned char>(body[i]) : 0; };
    bool ts = u(0) == 0x47 && (body.size() < 189 || u(188) == 0x47);
    bool flv = u(0) == 0x46 && u(1) == 0x4C && u(2) == 0x56;
    bool ebml = u(0) == 0x1A && u(1) == 0x45 && u(2) == 0xDF && u(3) == 0xA3;
    bool id3 = u(0) == 0x49 && u(1) == 0x44 && u(2) == 0x33;
    bool mp4 = body.left(128).contains("ftyp");
    if (ts || flv || ebml || id3 || mp4) return StreamVerdict::Ok;
    auto ct = contentType.toLower();
    if (ct.startsWith("video/") || ct.startsWith("audio/") || ct.contains("mpegurl") || ct.contains("dash+xml") || ct.contains("octet-stream")) return StreamVerdict::Ok;
    if (ct.startsWith("text/") || ct.contains("json") || lower.startsWith("{") || lower.startsWith("[")) {
        setReason("Réponse non vidéo"); return StreamVerdict::Dead;
    }
    return StreamVerdict::Ok;
}

Store::Store(const QString& path) {
    connection = QUuid::createUuid().toString();
    db = QSqlDatabase::addDatabase("QSQLITE", connection);
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=10000");
    require(db.open(), db.lastError().text());
    exec("PRAGMA journal_mode=WAL");
    exec("PRAGMA synchronous=NORMAL");
    exec("CREATE TABLE IF NOT EXISTS channels(id TEXT PRIMARY KEY,name TEXT,tvg TEXT,logo TEXT,category TEXT,url TEXT,agent TEXT,referer TEXT,source TEXT,epg TEXT,favorite INTEGER DEFAULT 0,failures INTEGER DEFAULT 0,failedAt INTEGER DEFAULT 0,active INTEGER DEFAULT 1,country TEXT DEFAULT '',language TEXT DEFAULT '')");
    exec("CREATE TABLE IF NOT EXISTS aliases(source TEXT,id TEXT,norm TEXT,PRIMARY KEY(source,id,norm))");
    exec("CREATE TABLE IF NOT EXISTS programs(source TEXT,id TEXT,start INTEGER,end INTEGER,title TEXT,description TEXT DEFAULT '',PRIMARY KEY(source,id,start))");
    exec("CREATE INDEX IF NOT EXISTS epg_lookup ON programs(source,id,end,start)");
    exec("CREATE TABLE IF NOT EXISTS statuses(type TEXT PRIMARY KEY,success INTEGER,error TEXT)");
    // Auto-migration for existing DBs
    auto migrate = [&](const QString& sql) { QSqlQuery q(db); q.exec(sql); };
    migrate("ALTER TABLE channels ADD COLUMN country TEXT DEFAULT ''");
    migrate("ALTER TABLE channels ADD COLUMN language TEXT DEFAULT ''");
    migrate("ALTER TABLE programs ADD COLUMN description TEXT DEFAULT ''");
}

Store::~Store() { db.close(); db = QSqlDatabase(); QSqlDatabase::removeDatabase(connection); }
QSqlQuery Store::query(const QString& sql, const QVariantList& args) {
    QSqlQuery q(db);
    require(q.prepare(sql), q.lastError().text());
    for (auto& a : args) q.addBindValue(a);
    require(q.exec(), q.lastError().text());
    return q;
}
void Store::exec(const QString& sql, const QVariantList& args) { query(sql, args); }

QList<Channel> Store::channels(bool all) {
    auto q = query("SELECT id,name,tvg,logo,category,url,agent,referer,source,epg,favorite,failures,failedAt,country,language,active FROM channels " + QString(all ? "" : "WHERE active=1 ") + "ORDER BY active DESC, name COLLATE NOCASE");
    QList<Channel> out;
    while (q.next()) {
        out.append({
            q.value(0).toString(), q.value(1).toString(), q.value(2).toString(), q.value(3).toString(),
            q.value(4).toString(), q.value(5).toString(), q.value(6).toString(), q.value(7).toString(),
            q.value(8).toString(), q.value(9).toString(), q.value(10).toBool(), q.value(11).toInt(),
            q.value(12).toLongLong(), q.value(13).toString(), q.value(14).toString(), q.value(15).toBool()
        });
    }
    return out;
}

Programs Store::programs(const Channel& c, qint64 from, qint64 to) {
    auto q = query("SELECT start,end,title,description FROM programs WHERE source=? AND id=? AND end>? AND start<? ORDER BY start", {c.source, c.epg, from, to});
    Programs out;
    while (q.next()) out << Program{q.value(0).toLongLong(), q.value(1).toLongLong(), q.value(2).toString(), q.value(3).toString()};
    return out;
}

QList<Status> Store::statuses() {
    auto q = query("SELECT type,success,error FROM statuses");
    QList<Status> out;
    while (q.next()) out << Status{q.value(0).toString(), q.value(1).toLongLong(), q.value(2).toString()};
    return out;
}

void Store::associate(const QStringList& sources) {
    auto q = query("SELECT source,id,norm FROM aliases");
    QList<Alias> aliases;
    while (q.next()) aliases << Alias{q.value(0).toString(), q.value(1).toString(), q.value(2).toString()};
    EpgIndex index(aliases, sources);
    for (auto& c : channels(true)) {
        auto m = index.match(c);
        QString src = m ? m->source : QString(), id = m ? m->id : QString();
        if (src != c.source || id != c.epg) exec("UPDATE channels SET source=?,epg=? WHERE id=?", {src, id, c.id});
    }
}

void Store::replacePlaylist(const QList<Channel>& fresh, const QStringList& sources, const QString& note) {
    require(!fresh.isEmpty(), "Playlist vide");
    require(db.transaction(), db.lastError().text());
    try {
        auto rows = mergePlaylist(fresh, channels(true));
        QSet<QString> keptIds;
        for (const auto& c : rows) keptIds.insert(c.id);
        for (const auto& c : channels(true)) if (!keptIds.contains(c.id)) exec("UPDATE channels SET failures=0,failedAt=0 WHERE id=?", {c.id});
        exec("UPDATE channels SET active=0");
        for (auto& c : rows) {
            exec("INSERT OR REPLACE INTO channels(id,name,tvg,logo,category,url,agent,referer,source,epg,favorite,failures,failedAt,active,country,language) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
                 {c.id, c.name, c.tvg, c.logo, c.category, c.url, c.agent, c.referer, c.source, c.epg, c.favorite, c.failures, c.failedAt, c.failures < 2 ? 1 : 0, c.country, c.language});
        }
        associate(sources);
        status("M3U", true, note);
        require(db.commit(), db.lastError().text());
    } catch (...) { db.rollback(); throw; }
}

void Store::ingestEpg(QIODevice& dev, const QString& source, const QStringList& priority, qint64 now) {
    exec("CREATE TEMP TABLE IF NOT EXISTS staged_aliases(source TEXT,id TEXT,norm TEXT,PRIMARY KEY(source,id,norm))");
    exec("CREATE TEMP TABLE IF NOT EXISTS staged_programs(source TEXT,id TEXT,start INTEGER,end INTEGER,title TEXT,description TEXT,PRIMARY KEY(source,id,start))");
    exec("DELETE FROM staged_aliases");
    exec("DELETE FROM staged_programs");
    require(db.transaction(), db.lastError().text());
    try {
        QXmlStreamReader xml(&dev);
        xml.setEntityExpansionLimit(1024);
        int count = 0;
        bool root = false;
        auto addAlias = [&](const QString& id, const QString& raw) {
            if (id.isEmpty()) return;
            QString n1 = normalize(raw);
            QString n2 = canonicalChannelName(raw);
            if (!n1.isEmpty()) exec("INSERT OR IGNORE INTO staged_aliases VALUES(?,?,?)", {source, id, n1});
            if (!n2.isEmpty() && n2 != n1) exec("INSERT OR IGNORE INTO staged_aliases VALUES(?,?,?)", {source, id, n2});
        };
        while (!xml.atEnd()) {
            require(!QThread::currentThread()->isInterruptionRequested(), "Synchronisation interrompue");
            xml.readNext();
            if (!xml.isStartElement()) continue;
            if (xml.name() == QStringLiteral("tv")) { root = true; continue; }
            if (xml.name() == QStringLiteral("channel")) {
                QString id = xml.attributes().value("id").toString();
                QString idNoExt = id;
                idNoExt.remove(QRegularExpression(R"(\.(?:ca[0-9]*|us[0-9]*|fr[0-9]*|uk[0-9]*|gb[0-9]*)$)", QRegularExpression::CaseInsensitiveOption));
                addAlias(id, idNoExt);
                while (xml.readNextStartElement()) {
                    if (xml.name() == QStringLiteral("display-name")) addAlias(id, xml.readElementText(QXmlStreamReader::SkipChildElements));
                    else xml.skipCurrentElement();
                }
            } else if (xml.name() == QStringLiteral("programme")) {
                auto a = xml.attributes();
                auto id = a.value("channel").toString();
                auto start = xmlTime(a.value("start").toString());
                auto end = xmlTime(a.value("stop").toString());
                QString title, desc;
                bool french = false, frenchDesc = false;
                while (xml.readNextStartElement()) {
                    if (xml.name() == QStringLiteral("title")) {
                        bool fr = xml.attributes().value("lang").startsWith(QStringLiteral("fr"), Qt::CaseInsensitive);
                        auto t = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
                        if (!t.isEmpty() && (title.isEmpty() || (fr && !french))) { title = t; french = fr; }
                    } else if (xml.name() == QStringLiteral("desc")) {
                        bool fr = xml.attributes().value("lang").startsWith(QStringLiteral("fr"), Qt::CaseInsensitive);
                        auto d = xml.readElementText(QXmlStreamReader::SkipChildElements).simplified();
                        if (!d.isEmpty() && (desc.isEmpty() || (fr && !frenchDesc))) { desc = d.left(220); frenchDesc = fr; }
                    } else xml.skipCurrentElement();
                }
                if (!id.isEmpty() && start > 0 && end > start && end > now - 21600 && start < now + 172800 && !title.isEmpty()) {
                    exec("INSERT OR REPLACE INTO staged_programs VALUES(?,?,?,?,?,?)", {source, id, start, end, title, desc});
                    ++count;
                }
            } else xml.skipCurrentElement();
        }
        require(!xml.hasError() && root && count > 0, xml.hasError() ? xml.errorString() : "Guide vide ou invalide");
        require(db.commit(), db.lastError().text());
        require(db.transaction(), db.lastError().text());
        exec("DELETE FROM aliases WHERE source=?", {source});
        exec("DELETE FROM programs WHERE source=?", {source});
        exec("INSERT INTO aliases SELECT * FROM staged_aliases");
        exec("INSERT INTO programs SELECT * FROM staged_programs");
        exec("DELETE FROM programs WHERE end<?", {now - 21600});
        associate(priority);
        status("EPG:" + source, true);
        require(db.commit(), db.lastError().text());
    } catch (...) { db.rollback(); throw; }
}

void Store::removeUnconfigured(const QStringList& sources) {
    auto q = query("SELECT DISTINCT source FROM aliases");
    QStringList old;
    bool has = false;
    while (q.next()) {
        auto s = q.value(0).toString();
        if (sources.contains(s)) has = true;
        else old << s;
    }
    if (!has && !sources.isEmpty()) return;
    require(db.transaction(), db.lastError().text());
    try {
        for (auto& s : old) {
            exec("DELETE FROM aliases WHERE source=?", {s});
            exec("DELETE FROM programs WHERE source=?", {s});
        }
        associate(sources);
        require(db.commit(), db.lastError().text());
    } catch (...) { db.rollback(); throw; }
}

void Store::favorite(const QString& id) { exec("UPDATE channels SET favorite=NOT favorite WHERE id=?", {id}); }
void Store::fail(const Channel& c) { exec("UPDATE channels SET failures=MIN(failures+1,60),failedAt=?,active=CASE WHEN failures+1>=2 THEN 0 ELSE active END WHERE id=? AND url=?", {QDateTime::currentSecsSinceEpoch(), c.id, c.url}); }
void Store::markDead(const Channel& c) { exec("UPDATE channels SET failures=CASE WHEN failures<2 THEN 2 ELSE MIN(failures+1,60) END,failedAt=?,active=0 WHERE id=? AND url=?", {QDateTime::currentSecsSinceEpoch(), c.id, c.url}); }
void Store::healthy(const Channel& c) { exec("UPDATE channels SET failures=0,failedAt=0,active=1 WHERE id=? AND url=?", {c.id, c.url}); }
void Store::resetHealth() { exec("UPDATE channels SET failures=0,failedAt=0,active=CASE WHEN failures>=2 THEN 1 ELSE active END"); }
void Store::applyBackupState(const QList<Channel>& rows) {
    require(db.transaction(), db.lastError().text());
    try {
        for (const auto& c : rows) {
            exec("UPDATE channels SET favorite=?,failures=?,failedAt=?,active=CASE WHEN ?>=2 THEN 0 WHEN active=1 THEN 1 WHEN failures>=2 THEN 1 ELSE active END WHERE (id=? AND url=?) OR url=?",
                 {c.favorite ? 1 : 0, qBound(0, c.failures, 60), c.failedAt, qBound(0, c.failures, 60), c.id, c.url, c.url});
        }
        require(db.commit(), db.lastError().text());
    } catch (...) { db.rollback(); throw; }
}
int Store::hiddenCount() { auto q = query("SELECT COUNT(*) FROM channels WHERE active=0 AND failures>=2"); return q.next() ? q.value(0).toInt() : 0; }
void Store::status(const QString& type, bool success, const QString& error) {
    exec("INSERT INTO statuses VALUES(?,?,?) ON CONFLICT(type) DO UPDATE SET success=CASE WHEN excluded.success>0 THEN excluded.success ELSE statuses.success END,error=excluded.error",
         {type, success ? QDateTime::currentSecsSinceEpoch() : 0, error});
}

static QString backupEncodeField(const QString& value) {
    return QString::fromLatin1(value.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}
static QString backupDecodeField(const QString& value, const char* label) {
    auto result = QByteArray::fromBase64Encoding(value.toLatin1(), QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    require(static_cast<bool>(result), QString("Champ de sauvegarde invalide (%1)").arg(label));
    return QString::fromUtf8(result.decoded);
}

QString encodeBackup(const Config& cfg, const QList<Channel>& channels) {
    QString out = "AUTOIPTV-BACKUP\t1\n";
    out += "setting\tm3uUrls\t" + backupEncodeField(deduplicateUrls(cfg.m3uUrls).join('\n')) + "\n";
    out += "setting\tepgUrls\t" + backupEncodeField(deduplicateUrls(cfg.epgUrls).join('\n')) + "\n";
    out += QString("setting\thideOffline\t%1\n").arg(cfg.hide ? 1 : 0);
    out += QString("setting\tpreviewMuted\t%1\n").arg(cfg.previewMuted ? 1 : 0);
    out += QString("setting\tpreviewVolume\t%1\n").arg(qBound(0, cfg.previewVolume, 100));
    out += "setting\ttimeZone\t" + backupEncodeField(cfg.timeZone.isEmpty() ? "auto" : cfg.timeZone) + "\n";
    out += "setting\tlanguage\t" + backupEncodeField(cfg.language.isEmpty() ? "auto" : cfg.language) + "\n";
    for (const auto& c : channels) {
        if (!c.favorite && c.failures <= 0) continue;
        qint64 failedMs = c.failedAt > 0 ? c.failedAt * 1000 : 0;
        out += "channel\t" + backupEncodeField(c.id) + "\t" + backupEncodeField(c.url) + "\t" +
            (c.favorite ? "1" : "0") + "\t" + QString::number(qBound(0, c.failures, 60)) + "\t" +
            QString::number(failedMs) + "\n";
    }
    return out;
}

BackupData decodeBackup(const QString& text) {
    BackupData data;
    const auto lines = text.split('\n');
    bool header = false;
    for (auto raw : lines) {
        if (raw.endsWith('\r')) raw.chop(1);
        if (raw.trimmed().isEmpty()) continue;
        if (!header) {
            require(raw == "AUTOIPTV-BACKUP\t1", "Format de sauvegarde non reconnu");
            header = true;
            continue;
        }
        const auto parts = raw.split('\t');
        if (parts.isEmpty()) continue;
        if (parts[0] == "setting") {
            require(parts.size() >= 3, "Ligne de paramètre invalide");
            if (parts[1] == "m3uUrls") {
                data.config.m3uUrls = deduplicateUrls(backupDecodeField(parts[2], "m3uUrls").split('\n', Qt::SkipEmptyParts));
            } else if (parts[1] == "epgUrls") {
                data.config.epgUrls = deduplicateUrls(backupDecodeField(parts[2], "epgUrls").split('\n', Qt::SkipEmptyParts));
            } else if (parts[1] == "hideOffline") {
                data.config.hide = parts[2] == "1";
            } else if (parts[1] == "previewMuted") {
                data.config.previewMuted = parts[2] == "1";
            } else if (parts[1] == "previewVolume") {
                bool ok = false; int v = parts[2].toInt(&ok);
                data.config.previewVolume = qBound(0, ok ? v : 50, 100);
            } else if (parts[1] == "timeZone") {
                data.config.timeZone = backupDecodeField(parts[2], "timeZone").trimmed();
                if (data.config.timeZone.isEmpty()) data.config.timeZone = "auto";
            } else if (parts[1] == "language") {
                data.config.language = backupDecodeField(parts[2], "language").trimmed();
                if (data.config.language.isEmpty()) data.config.language = "auto";
            }
        } else if (parts[0] == "channel") {
            require(parts.size() >= 6, "Ligne de chaîne invalide");
            Channel c;
            c.id = backupDecodeField(parts[1], "id");
            c.url = backupDecodeField(parts[2], "url");
            c.favorite = parts[3] == "1";
            bool ok = false; int failures = parts[4].toInt(&ok);
            c.failures = qBound(0, ok ? failures : 0, 60);
            bool okTime = false; qint64 failedMs = parts[5].toLongLong(&okTime);
            if (!okTime || failedMs <= 0) c.failedAt = 0;
            else c.failedAt = failedMs >= 100000000000LL ? failedMs / 1000 : failedMs;
            c.active = c.failures < 2;
            require(!c.url.isEmpty(), "URL de chaîne absente dans la sauvegarde");
            data.channels.append(c);
        } else {
            require(false, "Ligne de sauvegarde inconnue");
        }
    }
    require(header, "Format de sauvegarde non reconnu");
    require(!data.config.m3uUrls.isEmpty(), "La sauvegarde ne contient aucune source M3U");
    auto validUrl = [](const QString& value) {
        QUrl u(value);
        return u.isValid() && !u.host().isEmpty() && (u.scheme() == "http" || u.scheme() == "https");
    };
    for (const auto& url : data.config.m3uUrls) require(validUrl(url), "URL M3U invalide dans la sauvegarde");
    for (const auto& url : data.config.epgUrls) require(validUrl(url), "URL EPG invalide dans la sauvegarde");
    for (const auto& channel : data.channels) require(validUrl(channel.url), "URL de chaîne invalide dans la sauvegarde");
    return data;
}

class GzipDevice : public QIODevice {
    gzFile file = nullptr;
    qint64 remaining = 768LL * 1024 * 1024;
public:
    explicit GzipDevice(const QString& p) { file = gzopen(QFile::encodeName(p).constData(), "rb"); if (file) open(ReadOnly); }
    ~GzipDevice() override { if (file) gzclose(file); }
    bool isSequential() const override { return true; }
protected:
    qint64 readData(char* data, qint64 max) override {
        if (!file) return -1;
        auto n = gzread(file, data, unsigned(qMin(max, 65536LL)));
        if (n < 0) { setErrorString("GZIP invalide"); return -1; }
        remaining -= n;
        if (remaining < 0) { setErrorString("Guide trop volumineux"); return -1; }
        return n;
    }
    qint64 writeData(const char*, qint64) override { return -1; }
};

void Store::ingestEpgFile(const QString& path, const QString& source, const QStringList& priority, qint64 now) {
    GzipDevice gz(path);
    require(gz.isOpen(), "GZIP illisible");
    ingestEpg(gz, source, priority, now);
}


struct RawHttpResponse {
    int status = 0;
    QByteArray body;
    QString contentType;
    QUrl finalUrl;
    QString error;
    bool timedOut = false;
};

static bool parseHttpUrl(const QUrl& in, QUrl* out, QString* error) {
    QUrl u = in;
    if (!u.isValid() || u.host().isEmpty() || (u.scheme() != "http" && u.scheme() != "https")) {
        if (error) *error = "URL invalide";
        return false;
    }
    if (u.path().isEmpty()) u.setPath("/");
    if (out) *out = u;
    return true;
}

static QString httpReason(const QString& fallback) { return fallback.isEmpty() ? QStringLiteral("Erreur réseau") : fallback; }

// Minimal HTTP/1.1 GET fetcher using sockets (no QNetworkAccessManager).
// Avoids Qt 6.12.1 QHttpNetworkConnectionChannel SSL-close/readyRead null-deref.
static RawHttpResponse rawHttpGet(const QUrl& startUrl, const QByteArray& userAgent, const QByteArray& referer,
                                  qint64 maxBody, int timeoutMs, QIODevice* sink = nullptr) {
    RawHttpResponse out;
    QUrl current = startUrl;
    const int maxRedirects = 5;
    for (int redirect = 0; redirect <= maxRedirects; ++redirect) {
        out = RawHttpResponse{};
        out.finalUrl = current;
        QUrl u;
        if (!parseHttpUrl(current, &u, &out.error)) return out;
        out.finalUrl = u;
        const bool ssl = u.scheme().compare("https", Qt::CaseInsensitive) == 0;
        const quint16 port = quint16(u.port(ssl ? 443 : 80));
        std::unique_ptr<QTcpSocket> tcp = ssl ? std::make_unique<QSslSocket>() : std::make_unique<QTcpSocket>();
        QSslSocket* ss = qobject_cast<QSslSocket*>(tcp.get());

        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        QByteArray buf;
        QByteArray headerBuf;
        bool headersDone = false;
        bool chunked = false;
        qint64 contentLength = -1;
        qint64 bodyRead = 0;
        qint64 chunkRemaining = -1;
        bool chunkNeedSizeLine = true;
        int status = 0;
        QString contentType;
        QString location;
        QString connectionHeader;
        QString transferEncoding;
        bool responseDone = false;
        bool responseError = false;

        auto finish = [&](const QString& err = QString(), bool to = false) {
            if (loop.isRunning()) {
                out.error = err;
                out.timedOut = to;
                loop.quit();
            }
        };

        QObject::connect(&timer, &QTimer::timeout, &loop, [&]() {
            out.timedOut = true;
            finish("Délai dépassé", true);
            tcp->abort();
        });

        auto failSocket = [&]() {
            if (responseDone) return;
            responseError = true;
            finish(httpReason(tcp->errorString()));
        };

        QObject::connect(tcp.get(), &QTcpSocket::errorOccurred, &loop, [&](QAbstractSocket::SocketError) {
            if (responseDone) return;
            // If we already got a full content-length body, EOF/error can be harmless.
            if (!headersDone) { failSocket(); return; }
            if (contentLength >= 0 && bodyRead >= contentLength) { responseDone = true; finish(); return; }
            // EOF-delimited body (HTTP/1.0 or Connection: close without length): accept if we read something
            // or status is a no-body status.
            if (contentLength < 0 && !chunked) {
                if (bodyRead > 0 || status == 204 || status == 304 || (status >= 100 && status < 200)) { responseDone = true; finish(); return; }
            }
            failSocket();
        });
        if (ss) {
            QObject::connect(ss, &QSslSocket::sslErrors, &loop, [&](const QList<QSslError>& errs) {
                QStringList msgs; for (const auto& e : errs) msgs << e.errorString();
                responseError = true;
                finish(msgs.isEmpty() ? QStringLiteral("Erreur SSL") : msgs.join("; "));
                ss->abort();
            });
        }

        auto parseHeaders = [&]() -> bool {
            int sep = headerBuf.indexOf("\r\n\r\n");
            int sepLen = 4;
            if (sep < 0) { sep = headerBuf.indexOf("\n\n"); sepLen = 2; }
            if (sep < 0) return false;
            QByteArray raw = headerBuf.left(sep);
            QByteArray rest = headerBuf.mid(sep + sepLen);
            headerBuf.clear();
            QList<QByteArray> lines = raw.replace("\r\n", "\n").split('\n');
            if (lines.isEmpty()) { out.error = "Réponse HTTP invalide"; return true; }
            QByteArray statusLine = lines.takeFirst();
            QList<QByteArray> parts = statusLine.split(' ');
            if (parts.size() < 2) { out.error = "Réponse HTTP invalide"; return true; }
            status = parts[1].toInt();
            for (const QByteArray& line : lines) {
                int colon = line.indexOf(':');
                if (colon <= 0) continue;
                QByteArray name = line.left(colon).trimmed().toLower();
                QString value = QString::fromLatin1(line.mid(colon + 1).trimmed());
                if (name == "content-type") contentType = value.section(';', 0, 0).trimmed();
                else if (name == "location") location = value;
                else if (name == "content-length") contentLength = value.toLongLong();
                else if (name == "transfer-encoding") transferEncoding = value.toLower();
                else if (name == "connection") connectionHeader = value.toLower();
            }
            chunked = transferEncoding.contains("chunked");
            headersDone = true;
            out.status = status;
            out.contentType = contentType;
            buf = rest;
            return true;
        };

        auto appendBody = [&](const QByteArray& data) -> bool {
            if (data.isEmpty()) return true;
            bodyRead += data.size();
            if (sink) {
                if (sink->write(data) != data.size()) { out.error = "Écriture impossible"; return false; }
            } else {
                if (out.body.size() < maxBody) out.body += data.left(qMax<qsizetype>(0, qsizetype(maxBody - out.body.size())));
            }
            if (maxBody > 0 && bodyRead >= maxBody && !sink) return false; // enough for probe
            return true;
        };

        auto processBodyBytes = [&](QByteArray data) {
            if (!chunked) {
                if (!appendBody(data)) { responseDone = true; finish(); tcp->abort(); return; }
                if (contentLength >= 0 && bodyRead >= contentLength) { responseDone = true; finish(); tcp->disconnectFromHost(); return; }
                return;
            }
            // minimal chunked decoder
            buf += data;
            while (true) {
                if (chunkNeedSizeLine) {
                    int nl = buf.indexOf("\n");
                    if (nl < 0) return;
                    QByteArray line = buf.left(nl).trimmed();
                    buf.remove(0, nl + 1);
                    bool ok = false;
                    chunkRemaining = line.left(line.indexOf(';')).trimmed().toLongLong(&ok, 16);
                    if (!ok) { responseError = true; finish("Réponse HTTP chunked invalide"); tcp->abort(); return; }
                    chunkNeedSizeLine = false;
                    if (chunkRemaining == 0) { responseDone = true; finish(); tcp->disconnectFromHost(); return; }
                }
                if (chunkRemaining > 0) {
                    qint64 take = qMin<qint64>(chunkRemaining, buf.size());
                    if (take <= 0) return;
                    QByteArray part = buf.left(int(take));
                    buf.remove(0, int(take));
                    chunkRemaining -= take;
                    if (!appendBody(part)) { responseDone = true; finish(); tcp->abort(); return; }
                    if (chunkRemaining == 0) { /* expect trailing CRLF */ }
                    else return;
                }
                if (chunkRemaining == 0) {
                    if (buf.size() < 2) return;
                    if (buf.startsWith("\r\n")) buf.remove(0, 2);
                    else if (buf.startsWith("\n")) buf.remove(0, 1);
                    else { responseError = true; finish("Réponse HTTP chunked invalide"); tcp->abort(); return; }
                    chunkNeedSizeLine = true;
                    chunkRemaining = -1;
                }
            }
        };

        QObject::connect(tcp.get(), &QTcpSocket::readyRead, &loop, [&]() {
            QByteArray data = tcp->readAll();
            if (!headersDone) {
                headerBuf += data;
                if (!parseHeaders()) {
                    if (headerBuf.size() > 128 * 1024) { responseError = true; finish("En-têtes HTTP trop grands"); tcp->abort(); }
                    return;
                }
                // Redirect?
                if (status >= 300 && status < 400 && !location.isEmpty() && redirect < maxRedirects) {
                    QUrl loc(location);
                    if (loc.isRelative()) loc = u.resolved(loc);
                    current = loc;
                    out.finalUrl = current;
                    responseDone = true;
                    timer.stop();
                    tcp->abort();
                    loop.quit();
                    return;
                }
                if (status >= 100 && status < 200) {
                    // ignore interim response; reset for real headers
                    headersDone = false; status = 0; contentType.clear(); location.clear(); contentLength = -1;
                    transferEncoding.clear(); chunked = false; bodyRead = 0; out.body.clear();
                    // buf may contain next header start
                    if (!buf.isEmpty()) { headerBuf = buf; buf.clear(); if (parseHeaders()) { /* handled */ } }
                    if (!headersDone) return;
                }
                data = buf;
                buf.clear();
            }
            if (headersDone) processBodyBytes(data);
        });

        QObject::connect(tcp.get(), &QTcpSocket::disconnected, &loop, [&]() {
            if (responseDone || responseError) { if (loop.isRunning()) loop.quit(); return; }
            if (headersDone && (contentLength < 0 || bodyRead >= contentLength || !chunked)) { responseDone = true; finish(); }
            else if (!headersDone) failSocket();
            else { responseError = true; finish("Connexion fermée"); }
        });

        timer.start(qMax(250, timeoutMs));
        if (ss) {
            QObject::connect(ss, &QSslSocket::encrypted, &loop, [&]() {
                QByteArray path = u.path(QUrl::FullyEncoded).isEmpty() ? QByteArray("/") : u.path(QUrl::FullyEncoded).toUtf8();
                QByteArray query = u.hasQuery() ? (QByteArray("?") + u.query(QUrl::FullyEncoded).toUtf8()) : QByteArray();
                QByteArray req;
                req += "GET " + path + query + " HTTP/1.1\r\n";
                QByteArray host = u.host(QUrl::FullyEncoded).toUtf8();
                if (u.port() > 0 && u.port() != 443) host += ":" + QByteArray::number(u.port());
                req += "Host: " + host + "\r\n";
                req += "User-Agent: " + (userAgent.isEmpty() ? QByteArray("AutoIPTV/1.0") : userAgent) + "\r\n";
                req += "Accept: */*\r\n";
                req += "Accept-Encoding: identity\r\n";
                if (!referer.isEmpty()) req += "Referer: " + referer + "\r\n";
                req += "Connection: close\r\n\r\n";
                tcp->write(req);
            });
            ss->setPeerVerifyName(u.host());
            ss->connectToHostEncrypted(u.host(), port);
        } else {
            QObject::connect(tcp.get(), &QTcpSocket::connected, &loop, [&]() {
                QByteArray path = u.path(QUrl::FullyEncoded).isEmpty() ? QByteArray("/") : u.path(QUrl::FullyEncoded).toUtf8();
                QByteArray query = u.hasQuery() ? (QByteArray("?") + u.query(QUrl::FullyEncoded).toUtf8()) : QByteArray();
                QByteArray req;
                req += "GET " + path + query + " HTTP/1.1\r\n";
                QByteArray host = u.host(QUrl::FullyEncoded).toUtf8();
                if (u.port() > 0 && u.port() != 80) host += ":" + QByteArray::number(u.port());
                req += "Host: " + host + "\r\n";
                req += "User-Agent: " + (userAgent.isEmpty() ? QByteArray("AutoIPTV/1.0") : userAgent) + "\r\n";
                req += "Accept: */*\r\n";
                req += "Accept-Encoding: identity\r\n";
                if (!referer.isEmpty()) req += "Referer: " + referer + "\r\n";
                req += "Connection: close\r\n\r\n";
                tcp->write(req);
            });
            tcp->connectToHost(u.host(), port);
        }

        loop.exec();
        timer.stop();
        // ensure socket is closed without lingering in Qt network stack callbacks
        if (tcp->state() != QAbstractSocket::UnconnectedState) {
            tcp->abort();
        }

        if (out.timedOut) { out.error = "Délai dépassé"; return out; }
        if (responseError && !responseDone) { if (out.error.isEmpty()) out.error = "Erreur réseau"; return out; }
        if (!headersDone && !responseError) { out.error = httpReason(tcp->errorString()); return out; }

        // Redirect handled by loop exit with new current
        if (status >= 300 && status < 400 && !location.isEmpty() && redirect < maxRedirects) {
            continue;
        }
        out.status = status;
        out.contentType = contentType;
        out.finalUrl = u;
        if (auto* f = qobject_cast<QFileDevice*>(sink)) f->flush();
        return out;
    }
    out.error = "Trop de redirections";
    return out;
}
struct Download { std::unique_ptr<QTemporaryFile> file; QUrl finalUrl; QString error; bool ok = false; };

// Téléchargements concurrents (nombre borné) vers des fichiers temporaires.
// Uses raw sockets instead of QNetworkAccessManager to avoid Qt 6.12.1 HTTP/SSL
// stack crashes (null protocolHandler in QHttpNetworkConnectionChannel).
static std::vector<Download> downloadAll(const QStringList& urls, qint64 limit, int parallel) {
    std::vector<Download> results(urls.size());
    std::atomic<int> next{0};
    QThread* owner = QThread::currentThread();
    const int workerCount = qMax(1, qMin(parallel, urls.size()));
    QList<QThread*> threads;
    threads.reserve(workerCount);
    for (int w = 0; w < workerCount; ++w) {
        QThread* t = QThread::create([&, owner]() {
            while (true) {
                if (owner->isInterruptionRequested()) break;
                int idx = next.fetch_add(1);
                if (idx >= urls.size()) break;
                QUrl u(urls[idx]);
                if (!u.isValid() || (u.scheme() != "https" && u.scheme() != "http") || u.host().isEmpty()) { results[idx].error = "URL invalide"; continue; }
                auto file = std::make_unique<QTemporaryFile>();
                if (!file->open()) { results[idx].error = file->errorString(); continue; }
                RawHttpResponse r = rawHttpGet(u, "AutoIPTV-PC/1.0", {}, limit, 25000, file.get());
                const bool tooBig = file->size() > limit;
                if (!tooBig && r.status >= 200 && r.status < 400 && r.error.isEmpty()) {
                    file->flush(); file->seek(0);
                    results[idx].file = std::move(file);
                    results[idx].ok = true;
                    results[idx].finalUrl = r.finalUrl.isValid() ? r.finalUrl : u;
                } else if (tooBig) {
                    results[idx].error = "Source trop volumineuse";
                } else {
                    results[idx].error = r.timedOut ? QString("Délai dépassé") : (r.error.isEmpty() ? QString("HTTP %1").arg(r.status) : r.error);
                }
            }
        });
        threads << t;
        t->start();
    }
    for (auto* t : threads) { t->wait(); delete t; }
    return results;
}

struct HealthSummary { int eliminated = 0; int restored = 0; int checked = 0; bool aborted = false; };

struct ProbeJob {
    Channel channel;
    QString url;
    QByteArray body;
    int status = 0;
    int depth = 0;
    int generation = 0;
    bool enough = false;
    bool timedOut = false;
    bool done = false;
    StreamVerdict verdict = StreamVerdict::Unreachable;
    QString reason;
    QNetworkReply* reply = nullptr;
};

static int probeTimeoutMs() {
    bool ok = false;
    int value = qEnvironmentVariableIntValue("AUTOIPTV_PROBE_TIMEOUT_MS", &ok);
    return ok && value >= 50 ? value : 4500;
}

static bool hasProbeOutage(const QList<ProbeJob>& jobs) {
    if (jobs.size() < 2) return false;
    for (const auto& j : jobs) if (j.verdict != StreamVerdict::Unreachable) return false;
    return true;
}

/** Probe jobs concurrently, following up to three HLS playlist/segment hops (PC aligned with Android).
 *  Uses raw sockets (no QNetworkAccessManager) to avoid Qt 6.12.1 HTTP/SSL stack crashes.
 *  Workers do blocking socket I/O; the calling thread keeps its event loop alive for local servers/tests. */
static bool runProbeBatch(QList<ProbeJob>& jobs, bool& interrupted) {
    if (jobs.isEmpty()) return true;
    interrupted = false;
    std::atomic<int> next{0};
    std::atomic<int> remaining{static_cast<int>(jobs.size())};
    QThread* owner = QThread::currentThread();
    const int timeout = probeTimeoutMs();
    const int workerCount = qMax(1, qMin(24, jobs.size()));
    QEventLoop loop;
    QTimer cancel;
    cancel.setInterval(200);
    QObject::connect(&cancel, &QTimer::timeout, &loop, [&]() {
        if (owner->isInterruptionRequested()) { interrupted = true; loop.quit(); }
    });
    cancel.start();
    QList<QThread*> threads;
    threads.reserve(workerCount);
    for (int w = 0; w < workerCount; ++w) {
        QThread* t = QThread::create([&, owner]() {
            while (true) {
                if (owner->isInterruptionRequested()) break;
                int idx = next.fetch_add(1);
                if (idx >= jobs.size()) break;
                auto& job = jobs[idx];
                job.url = job.channel.url;
                job.depth = 0;
                job.verdict = StreamVerdict::Unreachable;
                job.reason.clear();
                job.done = false;
                while (!owner->isInterruptionRequested()) {
                    QUrl u(job.url);
                    if (!u.isValid() || u.host().isEmpty() || (u.scheme() != "http" && u.scheme() != "https")) {
                        job.verdict = StreamVerdict::Dead; job.reason = "URL invalide"; job.done = true; break;
                    }
                    job.timedOut = false; job.enough = false; job.body.clear(); job.status = 0;
                    ++job.generation;
                    RawHttpResponse r = rawHttpGet(u,
                        job.channel.agent.isEmpty() ? QByteArray("AutoIPTV/1.0") : job.channel.agent.toUtf8(),
                        job.channel.referer.toUtf8(), 65536, timeout, nullptr);
                    job.status = r.status;
                    job.body = r.body;
                    job.timedOut = r.timedOut;
                    job.enough = (job.body.size() >= 32768);
                    const QString contentType = r.contentType;
                    const QUrl finalUrl = r.finalUrl.isValid() ? r.finalUrl : u;
                    const bool transportFailure = r.error.size() > 0 && (r.status < 100 || r.timedOut);
                    if (r.timedOut || transportFailure) {
                        job.verdict = StreamVerdict::Unreachable;
                        job.reason = r.timedOut ? "Délai dépassé" : httpReason(r.error);
                        job.done = true;
                        break;
                    }
                    if (r.status >= 100) {
                        job.verdict = classifyStreamResponse(r.status, r.body, contentType, &job.reason);
                        if (job.verdict == StreamVerdict::Ok && isHlsResponse(r.body, contentType)) {
                            if (job.depth < 3) {
                                QString nextUrl = hlsFirstUri(r.body, finalUrl);
                                if (!nextUrl.isEmpty()) {
                                    job.url = nextUrl;
                                    ++job.depth;
                                    continue; // follow HLS hop
                                }
                                job.verdict = StreamVerdict::Dead;
                                job.reason = "Playlist HLS invalide";
                            }
                        }
                    } else {
                        job.verdict = StreamVerdict::Unreachable;
                        job.reason = httpReason(r.error);
                    }
                    job.done = true;
                    break;
                }
                if (!job.done && owner->isInterruptionRequested()) {
                    job.verdict = StreamVerdict::Unreachable;
                    job.reason = "Interrompu";
                    job.done = true;
                }
                if (remaining.fetch_sub(1) == 1) {
                    QMetaObject::invokeMethod(&loop, [&loop]() { if (loop.isRunning()) loop.quit(); }, Qt::QueuedConnection);
                }
            }
        });
        threads << t;
        t->start();
    }
    loop.exec();
    for (auto* t : threads) { t->wait(); delete t; }
    interrupted = owner->isInterruptionRequested();
    return !interrupted;
}

static HealthSummary verifyActiveStreams(Store& store) {
    HealthSummary summary;
    const qint64 nowSec = QDateTime::currentSecsSinceEpoch();
    QList<Channel> candidates;
    for (const auto& c : store.channels(true)) {
        if (c.active || healthRetryDue(c, nowSec)) candidates << c;
    }
    summary.checked = candidates.size();
    if (candidates.isEmpty()) return summary;
    QList<ProbeJob> first;
    for (const auto& c : candidates) {
        ProbeJob job; job.channel = c; job.url = c.url; first << job;
    }
    bool interrupted = false;
    runProbeBatch(first, interrupted);
    if (interrupted || hasProbeOutage(first)) { summary.aborted = true; return summary; }

    // Ambiguous network errors get one immediate confirming probe.
    QList<ProbeJob> retries;
    for (const auto& j : first) {
        if (j.verdict != StreamVerdict::Unreachable) continue;
        ProbeJob retry; retry.channel = j.channel; retry.url = j.channel.url; retries << retry;
    }
    QList<ProbeJob> confirmed = first;
    if (!retries.isEmpty()) {
        bool interruptedRetry = false;
        runProbeBatch(retries, interruptedRetry);
        if (interruptedRetry) { summary.aborted = true; return summary; }
        QHash<QString, ProbeJob> byKey;
        for (const auto& r : retries) byKey.insert(r.channel.id + QChar(0) + r.channel.url, r);
        for (auto& j : confirmed) {
            if (j.verdict != StreamVerdict::Unreachable) continue;
            auto it = byKey.find(j.channel.id + QChar(0) + j.channel.url);
            if (it != byKey.end()) { j.verdict = it->verdict; j.reason = it->reason; }
        }
    }
    if (hasProbeOutage(confirmed)) { summary.aborted = true; return summary; }

    for (const auto& j : confirmed) {
        if (!j.done) continue;
        if (j.verdict == StreamVerdict::Ok) {
            if (j.channel.failures > 0 || !j.channel.active) {
                store.healthy(j.channel);
                if (!j.channel.active) ++summary.restored;
            }
        } else if (j.verdict == StreamVerdict::Dead) {
            if (j.channel.active) ++summary.eliminated;
            store.markDead(j.channel);
        } else {
            // Network errors were already retried; count a strike and require two strikes to eliminate.
            if (j.channel.active && j.channel.failures + 1 >= 2) ++summary.eliminated;
            store.fail(j.channel);
        }
    }
    return summary;
}

void Synchronizer::synchronize(Config cfg, bool playlist, bool epg, bool health) {
    QStringList errors;
    QStringList m3uList = deduplicateUrls(cfg.m3uUrls);
    QStringList epgList = deduplicateUrls(cfg.epgUrls);
    if (m3uList.isEmpty()) m3uList = defaultM3uUrls();

    try {
        Store s(path);
        if (playlist) {
            auto downloads = downloadAll(m3uList, 32LL * 1024 * 1024, 8);
            QList<Channel> combined;
            int m3uFailures = 0;
            for (auto& d : downloads) {   // ordre des sources conservé : la première source gagne à qualité égale
                if (!d.ok) { ++m3uFailures; continue; }
                try { combined.append(parseM3u(*d.file, d.finalUrl)); } catch (...) { ++m3uFailures; }
            }
            require(!QThread::currentThread()->isInterruptionRequested(), "Synchronisation interrompue");
            require(!combined.isEmpty(), QString("Impossible de charger les playlists M3U (%1/%2 en échec)").arg(m3uFailures).arg(m3uList.size()));
            auto fresh = deduplicateChannels(combined);
            QString note = m3uFailures > 0 ? QString("%1/%2 source(s) M3U ignorée(s)").arg(m3uFailures).arg(m3uList.size()) : QString();
            s.replacePlaylist(fresh, epgList, note);
        }
        if (epg && !QThread::currentThread()->isInterruptionRequested()) {
            auto downloads = downloadAll(epgList, 128LL * 1024 * 1024, 3);
            for (int i = 0; i < epgList.size(); ++i) {
                if (QThread::currentThread()->isInterruptionRequested()) break;
                const auto& url = epgList[i];
                auto& d = downloads[i];
                try {
                    require(d.ok, d.error);
                    s.ingestEpgFile(d.file->fileName(), url, epgList, QDateTime::currentSecsSinceEpoch());
                } catch (const std::exception& e) {
                    auto m = QString::fromUtf8(e.what());
                    s.status("EPG:" + url, false, m);
                    errors << "EPG : " + m;
                }
            }
            s.removeUnconfigured(epgList);
        }
        if ((health || playlist) && !QThread::currentThread()->isInterruptionRequested()) {
            auto hs = verifyActiveStreams(s);
            if (hs.aborted) {
                s.status("HEALTH", false, "Réseau indisponible — vérification des chaînes reportée");
            } else {
                QStringList parts;
                if (hs.eliminated > 0) parts << QString("%1 chaîne(s) non fonctionnelle(s) éliminée(s)").arg(hs.eliminated);
                if (hs.restored > 0) parts << QString("%1 chaîne(s) rétablie(s)").arg(hs.restored);
                parts << QString("%1 vérifiée(s)").arg(hs.checked);
                QString note = parts.join(" • ");
                s.status("HEALTH", true, note);
                if (hs.eliminated > 0) errors << QString("%1 chaîne(s) non fonctionnelle(s) éliminée(s)").arg(hs.eliminated);
            }
        }
    } catch (const std::exception& e) {
        errors << QString::fromUtf8(e.what());
    }
    emit finished(errors.isEmpty() ? "Synchronisation terminée" : errors.join(" • "));
}

QString defaultRecordingDir() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (base.isEmpty()) base = QDir::homePath();
    return QDir::cleanPath(base + "/AutoIPTV");
}

QString defaultTimeshiftDir() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty()) base = QDir::tempPath();
    return QDir::cleanPath(base + "/timeshift");
}

QString formatByteSize(qint64 bytes) {
    if (bytes < 0) bytes = 0;
    const double b = static_cast<double>(bytes);
    if (bytes >= 1024LL * 1024 * 1024 * 1024) return QString::number(b / (1024.0 * 1024.0 * 1024.0 * 1024.0), 'f', 2) + " To";
    if (bytes >= 1024LL * 1024 * 1024) return QString::number(b / (1024.0 * 1024.0 * 1024.0), 'f', 1) + " Go";
    if (bytes >= 1024LL * 1024) return QString::number(b / (1024.0 * 1024.0), 'f', 1) + " Mo";
    if (bytes >= 1024LL) return QString::number(b / 1024.0, 'f', 0) + " Ko";
    return QString::number(bytes) + " o";
}

QString formatDurationHms(qint64 totalSeconds) {
    if (totalSeconds < 0) totalSeconds = 0;
    const qint64 h = totalSeconds / 3600;
    const qint64 m = (totalSeconds % 3600) / 60;
    const qint64 s = totalSeconds % 60;
    if (h > 0) return QString("%1:%2:%3").arg(h, 2, 10, QChar('0')).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
    return QString("%1:%2").arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
}

QList<StorageVolume> availableStorageVolumes() {
    static const QSet<QByteArray> ignoredFs = {
        "tmpfs", "devtmpfs", "ramfs", "squashfs", "overlay", "proc", "sysfs",
        "cgroup", "cgroup2", "efivarfs", "autofs", "tracefs", "debugfs",
        "pstore", "mqueue", "hugetlbfs", "bpf", "binfmt_misc", "nsfs",
        "fuse.portal", "fuse.gvfsd-fuse", "fuse.revokefs-fuse", "fusectl",
        "securityfs", "configfs", "devpts", "rpc_pipefs", "sunrpc", "devfs"
    };
    QList<StorageVolume> out;
    QSet<QString> seen;
    for (const auto& vol : QStorageInfo::mountedVolumes()) {
        if (!vol.isValid() || !vol.isReady() || vol.isReadOnly()) continue;
        if (vol.bytesTotal() <= 0) continue;
        const QString root = QDir::cleanPath(vol.rootPath());
        if (root.isEmpty() || seen.contains(root)) continue;
        const QByteArray fs = vol.fileSystemType().toLower();
        if (ignoredFs.contains(fs)) continue;
#if defined(Q_OS_LINUX)
        if (!vol.isRoot()) {
            if (root == "/boot" || root.startsWith("/boot/") ||
                root.startsWith("/snap/") || root.startsWith("/sys/") ||
                root.startsWith("/proc/") || root.startsWith("/dev/") ||
                root.startsWith("/run/user/") || root.startsWith("/var/lib/docker") ||
                root.startsWith("/var/lib/containers")) {
                continue;
            }
        }
#elif defined(Q_OS_MACOS)
        if (!vol.isRoot() && !root.startsWith("/Volumes/")) continue;
#endif
        seen.insert(root);
        StorageVolume item;
        item.rootPath = root;
        item.bytesAvailable = vol.bytesAvailable();
        item.bytesTotal = vol.bytesTotal();
        item.isRoot = vol.isRoot();
        QString label = vol.displayName().trimmed();
        if (label.isEmpty() || label == root) {
            if (vol.isRoot()) label = QStringLiteral("Disque principal");
            else label = QFileInfo(root).fileName().isEmpty() ? root : QFileInfo(root).fileName();
        }
        item.name = label;
        out.append(item);
    }
    std::stable_sort(out.begin(), out.end(), [](const StorageVolume& a, const StorageVolume& b) {
        if (a.isRoot != b.isRoot) return a.isRoot;
        return a.rootPath < b.rootPath;
    });
    return out;
}

QString sanitizeFileComponent(const QString& raw, int maxLen) {
    QString s = raw.trimmed();
    QString out;
    out.reserve(s.size());
    for (const QChar ch : s) {
        const ushort code = ch.unicode();
        if (code < 0x20 || ch == '/' || ch == '\\' || ch == ':' || ch == '*' ||
            ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|') {
            out.append(QChar('_'));
        } else {
            out.append(ch);
        }
    }
    out.replace(QRegularExpression("\\s+"), "_");
    out.replace(QRegularExpression("_+"), "_");
    while (out.endsWith('.') || out.endsWith(' ') || out.endsWith('_')) out.chop(1);
    while (out.startsWith('.') || out.startsWith(' ') || out.startsWith('_')) out.remove(0, 1);
    if (maxLen > 0 && out.size() > maxLen) {
        out.truncate(maxLen);
        while (out.endsWith('.') || out.endsWith(' ') || out.endsWith('_')) out.chop(1);
    }
    static const QSet<QString> reserved = {
        "CON", "PRN", "AUX", "NUL",
        "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"
    };
    if (out.isEmpty() || reserved.contains(out.toUpper())) out = QStringLiteral("enregistrement");
    return out;
}

QString buildRecordingFilePath(const QString& dirPath, const QString& channelName, const QString& programTitle, const QDateTime& timestamp) {
    const QString cleanDir = QDir::cleanPath(dirPath.trimmed().isEmpty() ? defaultRecordingDir() : dirPath.trimmed());
    QString base = sanitizeFileComponent(channelName, 48);
    const QString prog = programTitle.trimmed();
    if (!prog.isEmpty() && prog != QStringLiteral("Programme non disponible") && prog != QStringLiteral("Horaire non disponible")) {
        base += QStringLiteral("_") + sanitizeFileComponent(prog, 48);
    }
    const QDateTime dt = timestamp.isValid() ? timestamp : QDateTime::currentDateTime();
    base += QStringLiteral("_") + dt.toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
    QDir dir(cleanDir);
    QString candidate = dir.filePath(base + QStringLiteral(".mkv"));
    int suffix = 2;
    while (QFileInfo::exists(candidate)) {
        candidate = dir.filePath(QString("%1_%2.mkv").arg(base).arg(suffix++));
    }
    return QDir::cleanPath(candidate);
}

bool prepareWritableDirectory(const QString& dirPath, QString* error, qint64* availableBytes) {
    const QString cleanDir = QDir::cleanPath(dirPath.trimmed());
    if (cleanDir.isEmpty()) {
        if (error) *error = QStringLiteral("Aucun dossier de destination sélectionné.");
        return false;
    }
    QDir dir(cleanDir);
    if (!dir.exists() && !QDir().mkpath(cleanDir)) {
        if (error) *error = QString("Impossible de créer le dossier : %1").arg(cleanDir);
        return false;
    }
    QTemporaryFile probe(dir.filePath(QStringLiteral(".autoiptv-write-test-XXXXXX")));
    probe.setAutoRemove(true);
    if (!probe.open()) {
        if (error) *error = QString("Dossier non accessible en écriture : %1").arg(cleanDir);
        return false;
    }
    probe.close();
    QStorageInfo storage(cleanDir);
    if (storage.isValid() && storage.isReady()) {
        const qint64 avail = storage.bytesAvailable();
        if (availableBytes) *availableBytes = avail;
        if (avail >= 0 && avail < 16LL * 1024 * 1024) {
            if (error) *error = QString("Espace disque insuffisant (%1 disponibles).").arg(formatByteSize(avail));
            return false;
        }
    } else if (availableBytes) {
        *availableBytes = -1;
    }
    return true;
}

QString resolveHighestHlsVariant(const QByteArray& body, const QUrl& baseUrl, bool* isMaster, bool* hasSeparateAudio) {
    if (isMaster) *isMaster = false;
    if (hasSeparateAudio) *hasSeparateAudio = false;
    if (!baseUrl.isValid()) return {};
    const QString text = streamSampleText(body, 131072);
    if (!text.contains(QStringLiteral("#EXTM3U"), Qt::CaseInsensitive)) return {};
    const QStringList rawLines = text.split(QRegularExpression("[\\r\\n]+"), Qt::SkipEmptyParts);
    bool master = false;
    bool sepAudio = false;
    for (const QString& raw : rawLines) {
        const QString line = raw.trimmed();
        if (line.startsWith(QStringLiteral("#EXT-X-STREAM-INF:"), Qt::CaseInsensitive)) master = true;
        if (line.startsWith(QStringLiteral("#EXT-X-MEDIA:"), Qt::CaseInsensitive) &&
            line.contains(QStringLiteral("TYPE=AUDIO"), Qt::CaseInsensitive) &&
            line.contains(QStringLiteral("URI="), Qt::CaseInsensitive)) {
            sepAudio = true;
        }
    }
    if (isMaster) *isMaster = master;
    if (hasSeparateAudio) *hasSeparateAudio = sepAudio;
    if (!master || sepAudio) return {};

    QRegularExpression bwRe(QStringLiteral("(?:^|,)\\s*(?:AVERAGE-)?BANDWIDTH=(\\d+)"), QRegularExpression::CaseInsensitiveOption);
    QRegularExpression resRe(QStringLiteral("RESOLUTION=\\d+x(\\d+)"), QRegularExpression::CaseInsensitiveOption);
    qint64 bestBw = -1;
    int bestHeight = -1;
    QString bestUri;
    bool expectUri = false;
    qint64 curBw = 0;
    int curHeight = 0;
    for (const QString& raw : rawLines) {
        const QString line = raw.trimmed();
        if (line.isEmpty()) continue;
        if (line.startsWith(QStringLiteral("#EXT-X-STREAM-INF:"), Qt::CaseInsensitive)) {
            expectUri = true;
            curBw = 0; curHeight = 0;
            // Prefer exact BANDWIDTH over AVERAGE-BANDWIDTH if both exist
            QRegularExpression exactBw(QStringLiteral("(?:^|,)\\s*BANDWIDTH=(\\d+)"), QRegularExpression::CaseInsensitiveOption);
            auto mExact = exactBw.match(line);
            if (mExact.hasMatch()) curBw = mExact.captured(1).toLongLong();
            else {
                auto mAny = bwRe.match(line);
                if (mAny.hasMatch()) curBw = mAny.captured(1).toLongLong();
            }
            auto mRes = resRe.match(line);
            if (mRes.hasMatch()) curHeight = mRes.captured(1).toInt();
        } else if (expectUri && !line.startsWith('#')) {
            expectUri = false;
            const QUrl resolved = baseUrl.resolved(QUrl(line));
            if (resolved.isValid() && (resolved.scheme() == QStringLiteral("http") || resolved.scheme() == QStringLiteral("https") || resolved.isLocalFile())) {
                if (curBw > bestBw || (curBw == bestBw && curHeight > bestHeight)) {
                    bestBw = curBw;
                    bestHeight = curHeight;
                    bestUri = resolved.isLocalFile() ? resolved.toLocalFile() : resolved.toString(QUrl::FullyEncoded);
                }
            }
        }
    }
    return bestUri;
}

QString resolvePlayableHlsUrl(const QString& url, const QString& userAgent, const QString& referer, int timeoutMs) {
    const QUrl u(url.trimmed());
    if (!u.isValid() || u.host().isEmpty() || (u.scheme() != QStringLiteral("http") && u.scheme() != QStringLiteral("https"))) {
        return url;
    }
    const QString pathLower = u.path().toLower();
    if (pathLower.endsWith(QStringLiteral(".ts")) || pathLower.endsWith(QStringLiteral(".mp4")) ||
        pathLower.endsWith(QStringLiteral(".mkv")) || pathLower.endsWith(QStringLiteral(".mpd")) ||
        pathLower.endsWith(QStringLiteral(".webm")) || pathLower.endsWith(QStringLiteral(".flv"))) {
        return url;
    }
    const QByteArray ua = userAgent.isEmpty() ? QByteArray("AutoIPTV/1.0") : userAgent.toUtf8();
    const RawHttpResponse r = rawHttpGet(u, ua, referer.toUtf8(), 131072, qBound(400, timeoutMs, 5000), nullptr);
    if (r.timedOut || r.status < 200 || r.status >= 300 || r.body.isEmpty()) return url;
    const QUrl finalUrl = r.finalUrl.isValid() ? r.finalUrl : u;
    const QString variant = resolveHighestHlsVariant(r.body, finalUrl);
    return variant.isEmpty() ? url : variant;
}
