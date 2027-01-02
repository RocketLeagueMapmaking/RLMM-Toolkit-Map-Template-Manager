#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>

#include <functional>

#include "MapTemplates.hpp"

class QNetworkReply;

// The GitHub repository with all map templates. This keeps the list and the images on this computer the same as its
// latest commit. Maps are only downloaded when they are needed, because they can be large.
class TemplateRepository : public QObject {
    Q_OBJECT
public:
    static const QUrl WEBSITE;

    explicit TemplateRepository(QObject* parent = nullptr);

    // Downloads the list, but only if there is a new commit. Does nothing while it is already running
    void update();
    bool isUpdating() const { return mIsUpdating; }

    // Downloads the maps that are not on this computer yet. downloaded() follows, maybe before this returns
    void download(const QList<MapTemplate>& maps);
    void cancelDownload();

signals:
    // With what went wrong, or an empty string. The list only changes if everything worked
    void updated(const QString& error);

    void downloadProgressed(int percent);
    void downloaded(const QString& error);

private:
    struct Image {
        QString name;    // Of its map
        QUrl url;
        QByteArray hash;
    };

    void get(const QUrl& url, const QByteArray& accept, const std::function<void(const QByteArray&)>& succeeded);
    void readFileList(const QByteArray& json);
    void readTemplates(const QByteArray& json);
    QUrl urlOf(const QString& path) const;
    void downloadNextImage();
    QString save() const;
    void finishUpdate(const QString& error);

    void downloadNextMap();
    void onMapDownloaded(const MapTemplate& map);

    QNetworkAccessManager mNetwork;
    bool mIsUpdating = false;
    QString mCommit;                     // Empty if the repository is
    QMap<QString, QJsonObject> mFiles;   // By path, as GitHub describes them
    QList<QJsonObject> mMaps;            // As they are saved
    QList<Image> mRemainingImages;
    QMap<QString, QByteArray> mImages;   // By the name of their map

    QList<MapTemplate> mRemainingMaps;
    QPointer<QNetworkReply> mMapReply;
    qint64 mTotalSize = 0;               // Of all maps of the download
    qint64 mFinishedSize = 0;
};
