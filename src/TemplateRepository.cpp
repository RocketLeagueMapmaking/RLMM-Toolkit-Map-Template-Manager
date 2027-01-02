#include "TemplateRepository.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStringList>

#include <algorithm>

#include "MapTemplates.hpp"
#include "PluginManifest.hpp"

const QUrl TemplateRepository::WEBSITE("https://github.com/RocketLeagueMapmaking/UDK-Map-Templates");

namespace {

Q_LOGGING_CATEGORY(pluginLog, PluginManifest::ID)

const QString API = "https://api.github.com/repos/RocketLeagueMapmaking/UDK-Map-Templates";
const QString FILES = "https://raw.githubusercontent.com/RocketLeagueMapmaking/UDK-Map-Templates";

const char* const LIST_FILE = "templates.json";    // In the repository
const QStringList MAP_EXTENSIONS = { "udk", "umap" };    // The same format
const int TIMEOUT_MS = 30000;
const int EMPTY_REPOSITORY = 409;    // GitHub's answer if there is no commit
const QByteArray PACKAGE_TAG = QByteArray::fromHex("c1832a9e");    // What all maps start with

QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool writeFile(const QString& path, const QByteArray& content) {
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.commit();
}

QNetworkRequest request(const QUrl& url, const QByteArray& accept) {
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "RLMM-Toolkit");
    request.setRawHeader("Accept", accept);
    request.setTransferTimeout(TIMEOUT_MS);
    return request;
}

// Deletes files of maps that are not in the repository anymore.
void clean(const QString& folder, const QSet<QString>& names) {
    for (const QFileInfo& file : QDir(folder).entryInfoList(QDir::Files)) {
        if (!names.contains(file.completeBaseName())) {
            QFile::remove(file.filePath());
        }
    }
}

}

TemplateRepository::TemplateRepository(QObject* parent) :
    QObject(parent)
{
}

// ---------- the list ----------

// GitHub only allows 60 of the API's requests per hour, so without a new commit, this is the only one.
void TemplateRepository::update() {
    if (mIsUpdating) {
        return;
    }
    mIsUpdating = true;
    mCommit.clear();
    mFiles.clear();
    mMaps.clear();
    mRemainingImages.clear();
    mImages.clear();
    get(API + "/commits/HEAD", "application/vnd.github.sha", [this](const QByteArray& commit) {
        static const QRegularExpression hash("^[0-9a-f]{40,64}$");
        mCommit = QString::fromLatin1(commit.trimmed());
        if (!hash.match(mCommit).hasMatch()) {
            finishUpdate("GitHub's answer is invalid");
        }
        else if (MapTemplates::commit() == mCommit) {
            finishUpdate({});
        }
        else {
            get(API + "/git/trees/" + mCommit + "?recursive=1", "application/vnd.github+json", [this](const QByteArray& json) {
                readFileList(json);
                });
        }
        });
}

void TemplateRepository::readFileList(const QByteArray& json) {
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    if (!root.value("tree").isArray()) {
        finishUpdate("GitHub's answer is invalid");
        return;
    }
    for (const QJsonValue& value : root.value("tree").toArray()) {
        const QJsonObject entry = value.toObject();
        if (entry.value("type").toString() == "blob") {
            mFiles.insert(entry.value("path").toString(), entry);
        }
    }
    if (!mFiles.contains(LIST_FILE)) {
        finishUpdate(QString("The repository does not have a %1").arg(LIST_FILE));
        return;
    }
    get(urlOf(LIST_FILE), "*/*", [this](const QByteArray& content) { readTemplates(content); });
}

// A mistake in an entry only affects this entry. The log says what it is.
void TemplateRepository::readTemplates(const QByteArray& json) {
    QJsonParseError error;
    const QJsonObject root = QJsonDocument::fromJson(json, &error).object();
    if (error.error != QJsonParseError::NoError) {
        finishUpdate(QString("%1 is invalid at byte %2: %3").arg(LIST_FILE).arg(error.offset).arg(error.errorString()));
        return;
    }
    if (!root.value("templates").isArray()) {
        finishUpdate(QString("%1 does not have a list of templates").arg(LIST_FILE));
        return;
    }

    QSet<QString> names;
    for (const QJsonValue& value : root.value("templates").toArray()) {
        const QJsonObject entry = value.toObject();
        const auto text = [&entry](const char* key) { return entry.value(QLatin1String(key)).toString().simplified(); };
        const QString path = text("file");
        const QFileInfo file(path);
        const QString name = file.completeBaseName();
        const QString problem = !mFiles.contains(path) ? "there is no such file"
            : !MAP_EXTENSIONS.contains(file.suffix(), Qt::CaseInsensitive) ? "it is not a .udk or .umap file"
            : !MapTemplates::isValidName(name) ? "its name can only have letters, digits, _ and -"
            : names.contains(name.toLower()) ? "there is another map with this name" : "";
        if (!problem.isEmpty()) {
            qCWarning(pluginLog).noquote() << "Skipped" << path << "in" << LIST_FILE << "because" << problem;
            continue;
        }
        names.insert(name.toLower());
        for (const char* const key : { "title", "description", "author", "version", "thumbnail" }) {
            if (text(key).isEmpty()) {
                qCWarning(pluginLog).noquote() << path << "has no" << key << "in" << LIST_FILE;
            }
        }

        mMaps.append({
            { "name", name },
            { "title", text("title").isEmpty() ? MapTemplates::titleFrom(name) : text("title") },
            { "description", text("description") },
            { "author", text("author") },
            { "version", text("version") },
            { "recommended", entry.value("recommended").toBool() },
            { "url", QString::fromLatin1(urlOf(path).toEncoded()) },
            { "hash", mFiles.value(path).value("sha") },
            { "size", mFiles.value(path).value("size") },
            });
        const QString thumbnail = text("thumbnail");
        if (mFiles.contains(thumbnail)) {
            mRemainingImages.append({ name, urlOf(thumbnail), mFiles.value(thumbnail).value("sha").toString().toLatin1() });
        }
        else if (!thumbnail.isEmpty()) {
            qCWarning(pluginLog).noquote() << "The thumbnail of" << path << "does not exist:" << thumbnail;
        }
    }
    downloadNextImage();
}

QUrl TemplateRepository::urlOf(const QString& path) const {
    return QUrl::fromEncoded((FILES + "/" + mCommit + "/").toLatin1() + QUrl::toPercentEncoding(path, "/"));
}

void TemplateRepository::downloadNextImage() {
    while (!mRemainingImages.isEmpty()) {
        const Image image = mRemainingImages.takeFirst();
        const QByteArray existing = readFile(MapTemplates::imagePath(image.name));
        if (MapTemplates::gitHash(existing) == image.hash) {
            mImages.insert(image.name, existing);
            continue;
        }
        get(image.url, "*/*", [this, image](const QByteArray& content) {
            mImages.insert(image.name, content);
            downloadNextImage();
            });
        return;
    }
    finishUpdate(save());
}

// Returns what went wrong, or an empty string.
QString TemplateRepository::save() const {
    for (auto image = mImages.begin(); image != mImages.end(); ++image) {
        const QString path = MapTemplates::imagePath(image.key());
        if (readFile(path) != *image && !writeFile(path, *image)) {
            return "Could not write " + QDir::toNativeSeparators(path);
        }
    }
    QJsonArray maps;
    QSet<QString> names;
    for (const QJsonObject& map : mMaps) {
        maps.append(map);
        names.insert(map.value("name").toString());
    }
    // Last, because the next update does nothing if this has the latest commit
    const QJsonDocument list(QJsonObject{ { "format", MapTemplates::LIST_FORMAT }, { "commit", mCommit }, { "maps", maps } });
    if (!writeFile(MapTemplates::listPath(), list.toJson())) {
        return "Could not write " + QDir::toNativeSeparators(MapTemplates::listPath());
    }
    clean(QFileInfo(MapTemplates::imagePath("x")).path(), QSet<QString>(mImages.keyBegin(), mImages.keyEnd()));
    clean(QFileInfo(MapTemplates::mapPath("x")).path(), names);
    qCInfo(pluginLog).noquote() << "Map templates in the repository:" << mMaps.size() << "as of commit" << mCommit.left(7);
    return {};
}

void TemplateRepository::finishUpdate(const QString& error) {
    mIsUpdating = false;
    if (!error.isEmpty()) {
        qCWarning(pluginLog).noquote() << "Could not update the list of map templates:" << error;
    }
    emit updated(error);
}

// ---------- maps ----------

void TemplateRepository::download(const QList<MapTemplate>& maps) {
    mRemainingMaps.clear();
    mTotalSize = 0;
    mFinishedSize = 0;
    for (const MapTemplate& map : maps) {
        if (MapTemplates::gitHash(readFile(MapTemplates::mapPath(map.name))) != map.hash) {
            mRemainingMaps.append(map);
            mTotalSize += map.size;
        }
    }
    downloadNextMap();
}

void TemplateRepository::cancelDownload() {
    if (mMapReply) {
        mMapReply->abort();    // Emits finished()
    }
}

void TemplateRepository::downloadNextMap() {
    if (mRemainingMaps.isEmpty()) {
        emit downloaded({});
        return;
    }
    const MapTemplate map = mRemainingMaps.takeFirst();
    mMapReply = mNetwork.get(request(map.url, "*/*"));
    connect(mMapReply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64) {
        emit downloadProgressed(int(100 * (mFinishedSize + received) / std::max<qint64>(mTotalSize, 1)));
        });
    connect(mMapReply, &QNetworkReply::finished, this, [this, map]() { onMapDownloaded(map); });
}

void TemplateRepository::onMapDownloaded(const MapTemplate& map) {
    QNetworkReply* reply = mMapReply;
    mMapReply = nullptr;
    reply->deleteLater();

    const QByteArray content = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
    const QString path = MapTemplates::mapPath(map.name);
    QString error;
    if (reply->error() == QNetworkReply::OperationCanceledError) {
        error = "Canceled";
    }
    else if (reply->error() != QNetworkReply::NoError) {
        error = QString("Could not download %1: %2").arg(map.name, reply->errorString());
    }
    else if (MapTemplates::gitHash(content) != map.hash) {
        error = "The download is not complete: " + map.name;
    }
    else if (!content.startsWith(PACKAGE_TAG)) {
        error = QString("The file in the repository is not a map: %1. Git LFS is not supported").arg(map.name);
    }
    else if (!writeFile(path, content)) {
        error = "Could not write " + QDir::toNativeSeparators(path);
    }
    if (!error.isEmpty()) {
        emit downloaded(error);
        return;
    }
    qCInfo(pluginLog).noquote() << "Downloaded" << map.name;
    mFinishedSize += map.size;
    downloadNextMap();
}

// ---------- requests ----------

void TemplateRepository::get(const QUrl& url, const QByteArray& accept, const std::function<void(const QByteArray&)>& succeeded) {
    QNetworkReply* reply = mNetwork.get(request(url, accept));
    connect(reply, &QNetworkReply::finished, this, [this, reply, succeeded]() {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() == QNetworkReply::NoError) {
            succeeded(reply->readAll());
        }
        else if (status == EMPTY_REPOSITORY) {
            finishUpdate(save());
        }
        else if (status == 403 || status == 429) {
            finishUpdate("GitHub's hourly request limit was reached, try again later");
        }
        else {
            finishUpdate(reply->errorString());
        }
        });
}
