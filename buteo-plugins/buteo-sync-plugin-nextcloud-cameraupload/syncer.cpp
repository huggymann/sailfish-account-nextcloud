// SPDX-FileCopyrightText: 2026 huggymann
//
// SPDX-License-Identifier: BSD-3-Clause

#include "syncer_p.h"

#include "networkrequestgenerator_p.h"
#include "networkreplyparser_p.h"
#include "logging.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QNetworkReply>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

#include <unistd.h>
#include <pwd.h>

// buteo
#include <SyncProfile.h>

// libaccounts-qt5
#include <Accounts/Account>
#include <Accounts/Manager>
#include <Accounts/Service>

namespace {

const QString ImagesPathKey = QStringLiteral("images_path");
const QString ServerAddressKey = QStringLiteral("server_address");
const QString ImagesServiceName = QStringLiteral("nextcloud-images");
const QString CameraSubDirectory = QStringLiteral("SailfishOS/Camera");

// A file modified more recently than this may still be written (e.g. a video being recorded).
const int MinimumFileAgeSeconds = 30;

const QStringList &mediaSuffixes()
{
    static const QStringList suffixes = {
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("heic"),
        QStringLiteral("heif"), QStringLiteral("dng"), QStringLiteral("webp"),
        QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("webm"), QStringLiteral("3gp"),
        QStringLiteral("mov")
    };
    return suffixes;
}

// A path setting may hold a full URL (as written by the account creation UI) or just a path.
QString pathFromSetting(const QString &value)
{
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty()) {
        return QString();
    }
    const QUrl url(trimmed);
    QString path = url.scheme().isEmpty() ? trimmed : url.path();
    while (path.length() > 1 && path.endsWith('/')) {
        path.chop(1);
    }
    return path;
}

QString fileNameFromHref(QString href)
{
    while (href.endsWith('/')) {
        href.chop(1);
    }
    return href.mid(href.lastIndexOf('/') + 1);
}

}

Syncer::Syncer(QObject *parent, Buteo::SyncProfile *syncProfile)
    : WebDavSyncer(parent, syncProfile, QStringLiteral("nextcloud-cameraupload"))
{
}

Syncer::~Syncer()
{
    cleanUp();
}

QStringList Syncer::cameraDirectories()
{
    // Jolla Camera saves into Pictures/Camera and Videos/Camera, on the device or on a memory card.
    QStringList roots;
    roots << QStandardPaths::writableLocation(QStandardPaths::HomeLocation);

    const struct passwd *pw = getpwuid(getuid());
    if (pw && pw->pw_name) {
        const QDir mediaDir(QStringLiteral("/run/media/") + QString::fromLocal8Bit(pw->pw_name));
        const QStringList cards = mediaDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &card : cards) {
            roots << mediaDir.absoluteFilePath(card);
        }
    }

    QStringList dirs;
    for (const QString &root : roots) {
        for (const QString &sub : { QStringLiteral("Pictures/Camera"), QStringLiteral("Videos/Camera") }) {
            const QString dir = QDir(root).absoluteFilePath(sub);
            if (QFileInfo(dir).isDir()) {
                dirs << dir;
            }
        }
    }
    return dirs;
}

QString Syncer::databasePath() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
            + QStringLiteral("/system/privileged/Nextcloud/cameraupload.db");
}

QString Syncer::signInServiceName() const
{
    // Accounts created before this service existed have no server address and credentials for it.
    // Use those of another service of the account then, preferably Images.
    Accounts::Manager manager;
    Accounts::Account *account = manager.account(m_accountId);
    if (!account) {
        return m_serviceName;
    }

    QString fallback;
    const Accounts::ServiceList services = account->services();
    for (const Accounts::Service &service : services) {
        account->selectService(service);
        if (account->value(ServerAddressKey).toString().isEmpty()) {
            continue;
        }
        if (service.name() == m_serviceName) {
            fallback.clear();
            break;
        }
        if (fallback.isEmpty() || service.name() == ImagesServiceName) {
            fallback = service.name();
        }
    }
    account->selectService(Accounts::Service());

    if (fallback.isEmpty()) {
        return m_serviceName;
    }
    qCDebug(lcNextcloud) << "Camera upload: no server address for" << m_serviceName
                         << ", signing in with" << fallback;
    return fallback;
}

QString Syncer::remoteDirectory()
{
    // Upload below the account's images folder, so the files also show up in the Gallery.
    Accounts::Manager manager;
    Accounts::Account *account = manager.account(m_accountId);
    QString imagesPath;
    if (account) {
        const Accounts::ServiceList services = account->services();
        for (const Accounts::Service &service : services) {
            if (service.name() == ImagesServiceName) {
                account->selectService(service);
                imagesPath = pathFromSetting(account->value(ImagesPathKey).toString());
            }
        }
        account->selectService(Accounts::Service());
    }

    if (imagesPath.isEmpty()) {
        imagesPath = QDir(webDavPath()).filePath(QStringLiteral("Photos"));
    }
    return QDir(imagesPath).filePath(CameraSubDirectory);
}

QList<Syncer::LocalFile> Syncer::findNewFiles(const QDateTime &activeSince)
{
    const QDateTime newestAllowed = QDateTime::currentDateTimeUtc().addSecs(-MinimumFileAgeSeconds);
    QList<LocalFile> files;
    QSet<QString> seen;

    const QStringList dirs = cameraDirectories();
    for (const QString &dir : dirs) {
        QDirIterator it(dir, QDir::Files | QDir::Readable);
        while (it.hasNext()) {
            it.next();
            const QFileInfo info = it.fileInfo();
            const QString path = info.canonicalFilePath();
            if (path.isEmpty() || seen.contains(path)
                    || info.fileName().startsWith('.')
                    || !mediaSuffixes().contains(info.suffix().toLower())) {
                continue;
            }
            seen.insert(path);

            const QDateTime modified = info.lastModified().toUTC();
            if (modified < activeSince || modified > newestAllowed || info.size() <= 0) {
                continue;
            }
            if (m_db.isUploaded(m_accountId, path, info.size(), modified)) {
                continue;
            }

            LocalFile file;
            file.path = path;
            file.size = info.size();
            file.modified = modified;
            files.append(file);
        }
    }

    std::sort(files.begin(), files.end(), [](const LocalFile &a, const LocalFile &b) {
        return a.modified < b.modified;
    });
    return files;
}

void Syncer::beginSync()
{
    if (!m_db.isOpen() && !m_db.open(databasePath())) {
        finishWithError(QStringLiteral("Cannot open camera upload database"));
        return;
    }

    const QDateTime activeSince = m_db.activeSince(m_accountId);
    m_pending = findNewFiles(activeSince);
    qCDebug(lcNextcloud) << "Camera upload: active since" << activeSince.toString(Qt::ISODate)
                         << "," << m_pending.count() << "new files";

    if (m_pending.isEmpty()) {
        finishWithSuccess();
        return;
    }

    m_remoteDirPath = remoteDirectory();
    listRemoteDirectory();
}

void Syncer::listRemoteDirectory()
{
    QNetworkReply *reply = m_requestGenerator->dirListing(m_remoteDirPath);
    if (!reply) {
        finishWithError(QStringLiteral("Directory list request failed"));
        return;
    }
    m_currentReply = reply;
    connect(reply, &QNetworkReply::finished, this, &Syncer::handleDirListingReply);
}

void Syncer::handleDirListingReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    reply->deleteLater();
    if (m_syncAborted) {
        return;
    }
    const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool created = reply->property("afterCreation").toBool();

    if (httpCode == 404 && !created) {
        // Create the missing folders below the user's WebDAV root, one level at a time.
        QString base = webDavPath();
        while (base.endsWith('/')) {
            base.chop(1);
        }
        QString relative = m_remoteDirPath;
        if (relative.startsWith(base + '/')) {
            relative = relative.mid(base.length() + 1);
        } else {
            base.clear();
        }
        QStringList pending;
        QString path = base;
        const QStringList parts = relative.split('/', QString::SkipEmptyParts);
        for (const QString &part : parts) {
            path += '/' + part;
            pending << path;
        }
        createRemoteDirectory(pending);
        return;
    }

    if (reply->error() != QNetworkReply::NoError) {
        finishWithHttpError(QStringLiteral("Remote directory listing failed"), httpCode);
        return;
    }

    m_remoteFiles.clear();
    const QList<NetworkReplyParser::Resource> resources =
            XmlReplyParser::parsePropFindResponse(reply->readAll());
    for (const NetworkReplyParser::Resource &resource : resources) {
        if (!resource.isCollection) {
            m_remoteFiles.insert(fileNameFromHref(resource.href), resource.size);
        }
    }

    uploadNext();
}

void Syncer::createRemoteDirectory(const QStringList &pendingPaths)
{
    if (pendingPaths.isEmpty()) {
        // Everything exists now; list it again (it is empty, unless created concurrently).
        QNetworkReply *reply = m_requestGenerator->dirListing(m_remoteDirPath);
        if (!reply) {
            finishWithError(QStringLiteral("Directory list request failed"));
            return;
        }
        reply->setProperty("afterCreation", true);
        m_currentReply = reply;
        connect(reply, &QNetworkReply::finished, this, &Syncer::handleDirListingReply);
        return;
    }

    QNetworkReply *reply = m_requestGenerator->dirCreation(pendingPaths.first());
    if (!reply) {
        finishWithError(QStringLiteral("Directory creation request failed"));
        return;
    }
    reply->setProperty("pendingPaths", QStringList(pendingPaths.mid(1)));
    m_currentReply = reply;
    connect(reply, &QNetworkReply::finished, this, &Syncer::handleDirCreationReply);
}

void Syncer::handleDirCreationReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    reply->deleteLater();
    if (m_syncAborted) {
        return;
    }
    const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (httpCode == 401) {
        finishWithHttpError(QStringLiteral("Directory creation failed"), httpCode);
        return;
    }
    // Other errors are expected for folders that already exist (405); whether the full path
    // exists in the end is checked by listing it again.
    createRemoteDirectory(reply->property("pendingPaths").toStringList());
}

QString Syncer::remoteFileName(const QString &localFileName, qint64 size, bool *alreadyUploaded) const
{
    *alreadyUploaded = false;
    if (!m_remoteFiles.contains(localFileName)) {
        return localFileName;
    }
    if (m_remoteFiles.value(localFileName) == size) {
        *alreadyUploaded = true;
        return localFileName;
    }

    const QFileInfo info(localFileName);
    const QString base = info.completeBaseName();
    const QString suffix = info.suffix().isEmpty() ? QString() : '.' + info.suffix();
    for (int n = 2; ; ++n) {
        const QString candidate = QStringLiteral("%1_%2%3").arg(base).arg(n).arg(suffix);
        if (!m_remoteFiles.contains(candidate)) {
            return candidate;
        }
        if (m_remoteFiles.value(candidate) == size) {
            *alreadyUploaded = true;
            return candidate;
        }
    }
}

void Syncer::uploadNext()
{
    delete m_currentFile;
    m_currentFile = nullptr;

    while (!m_pending.isEmpty()) {
        if (m_syncAborted) {
            return;
        }

        m_current = m_pending.takeFirst();
        const QFileInfo info(m_current.path);
        if (!info.exists() || info.size() != m_current.size) {
            qCDebug(lcNextcloud) << "Camera upload: file changed or removed since scan, skipping"
                                 << m_current.path;
            continue;
        }

        bool alreadyUploaded = false;
        const QString name = remoteFileName(info.fileName(), m_current.size, &alreadyUploaded);
        m_currentRemotePath = m_remoteDirPath + '/' + name;
        if (alreadyUploaded) {
            qCDebug(lcNextcloud) << "Camera upload: already on server:" << m_currentRemotePath;
            m_db.markUploaded(m_accountId, m_current.path, m_current.size, m_current.modified,
                              m_currentRemotePath);
            continue;
        }

        m_currentFile = new QFile(m_current.path);
        if (!m_currentFile->open(QIODevice::ReadOnly)) {
            qCWarning(lcNextcloud) << "Camera upload: cannot open" << m_current.path;
            delete m_currentFile;
            m_currentFile = nullptr;
            continue;
        }

        const QString mimeType = QMimeDatabase().mimeTypeForFile(info, QMimeDatabase::MatchExtension).name();
        QNetworkReply *reply = m_requestGenerator->uploadFile(mimeType, m_currentFile, m_current.size,
                                                              m_currentRemotePath, m_current.modified);
        if (!reply) {
            finishWithError(QStringLiteral("Upload request failed"));
            return;
        }
        qCDebug(lcNextcloud) << "Camera upload: uploading" << m_current.path << "to" << m_currentRemotePath;
        m_currentReply = reply;
        connect(reply, &QNetworkReply::finished, this, &Syncer::handleUploadReply);
        return;
    }

    qCDebug(lcNextcloud) << "Camera upload: uploaded" << m_uploadedCount << "files";
    finishWithSuccess();
}

void Syncer::handleUploadReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    reply->deleteLater();
    if (m_syncAborted) {
        return;
    }
    const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError) {
        // Stop here; the remaining files are tried again at the next sync.
        finishWithHttpError(QStringLiteral("Upload of %1 failed").arg(m_current.path), httpCode);
        return;
    }

    ++m_uploadedCount;
    m_remoteFiles.insert(fileNameFromHref(m_currentRemotePath), m_current.size);
    m_db.markUploaded(m_accountId, m_current.path, m_current.size, m_current.modified, m_currentRemotePath);
    uploadNext();
}

void Syncer::abortSync()
{
    WebDavSyncer::abortSync();
    if (m_currentReply) {
        m_currentReply->abort();
    }
}

void Syncer::cleanUp()
{
    if (m_currentReply) {
        m_currentReply->disconnect(this);
        m_currentReply->abort();
        m_currentReply = nullptr;
    }
    delete m_currentFile;
    m_currentFile = nullptr;
    m_pending.clear();
}

void Syncer::purgeAccount(int accountId)
{
    // Uploaded files stay on the server; only the local record of them goes.
    if (!m_db.isOpen() && !m_db.open(databasePath())) {
        return;
    }
    m_db.removeAccount(accountId);
}
