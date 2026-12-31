/*
 * SPDX-FileCopyrightText: 2026 huggymann
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef NEXTCLOUD_CAMERAUPLOAD_SYNCER_P_H
#define NEXTCLOUD_CAMERAUPLOAD_SYNCER_P_H

#include "webdavsyncer_p.h"
#include "uploaddatabase_p.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QStringList>

class QFile;
class QNetworkReply;

// Uploads photos and videos taken with the camera to the account's Nextcloud.
//
// Each sync:
//  1. finds new files in the camera folders (taken since the first sync and not yet uploaded);
//     if there are none, the sync ends without any network traffic,
//  2. lists the remote folder, creating it if needed,
//  3. uploads the files one at a time, oldest first, reading each from disk while it is sent,
//     and records each file once the server has accepted it.
// A file already on the server under the same name and size is recorded without uploading it
// again; a different file with the same name gets a "_n" suffix.
class Syncer : public WebDavSyncer
{
    Q_OBJECT

public:
    Syncer(QObject *parent, Buteo::SyncProfile *profile);
    ~Syncer();

    void abortSync() override;
    void purgeAccount(int accountId) override;

    static QStringList cameraDirectories();

private:
    struct LocalFile
    {
        QString path;
        qint64 size = 0;
        QDateTime modified;
    };

    void beginSync() override;
    QString signInServiceName() const override;
    void cleanUp() override;

    QString databasePath() const;
    QString remoteDirectory();
    QList<LocalFile> findNewFiles(const QDateTime &activeSince);

    void listRemoteDirectory();
    void handleDirListingReply();
    void createRemoteDirectory(const QStringList &pendingPaths);
    void handleDirCreationReply();

    void uploadNext();
    void handleUploadReply();
    QString remoteFileName(const QString &localFileName, qint64 size, bool *alreadyUploaded) const;

    UploadDatabase m_db;
    QList<LocalFile> m_pending;
    QHash<QString, qint64> m_remoteFiles; // file name -> size
    QString m_remoteDirPath;
    LocalFile m_current;
    QString m_currentRemotePath;
    QFile *m_currentFile = nullptr;
    QPointer<QNetworkReply> m_currentReply;
    int m_uploadedCount = 0;
};

#endif // NEXTCLOUD_CAMERAUPLOAD_SYNCER_P_H
