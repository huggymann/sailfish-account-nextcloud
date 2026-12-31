/*
 * SPDX-FileCopyrightText: 2026 huggymann
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef NEXTCLOUD_CAMERAUPLOAD_UPLOADDATABASE_P_H
#define NEXTCLOUD_CAMERAUPLOAD_UPLOADDATABASE_P_H

#include <QDateTime>
#include <QSqlDatabase>
#include <QString>

// Remembers, per account, which local camera files have been uploaded and since when camera
// upload is active. A file is identified by its path, size and modification time, so a file that
// was edited in place is uploaded again, while a file removed from the server is not.
class UploadDatabase
{
public:
    UploadDatabase();
    ~UploadDatabase();

    bool open(const QString &path);
    bool isOpen() const;

    // The time camera upload started for the account; files older than this are not uploaded.
    // Set to now the first time it is asked for.
    QDateTime activeSince(int accountId);

    bool isUploaded(int accountId, const QString &localPath, qint64 size, const QDateTime &modified);
    bool markUploaded(int accountId, const QString &localPath, qint64 size, const QDateTime &modified,
                      const QString &remotePath);

    bool removeAccount(int accountId);

private:
    QString m_connectionName;
    QSqlDatabase m_db;
};

#endif // NEXTCLOUD_CAMERAUPLOAD_UPLOADDATABASE_P_H
