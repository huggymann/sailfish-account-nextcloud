// SPDX-FileCopyrightText: 2026 huggymann
//
// SPDX-License-Identifier: BSD-3-Clause

#include "uploaddatabase_p.h"
#include "logging.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

UploadDatabase::UploadDatabase()
    : m_connectionName(QStringLiteral("nextcloud-cameraupload-%1").arg(quintptr(this)))
{
}

UploadDatabase::~UploadDatabase()
{
    if (m_db.isValid()) {
        m_db.close();
        m_db = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool UploadDatabase::open(const QString &path)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        qCWarning(lcNextcloud) << "Cannot create directory for" << path;
        return false;
    }

    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    m_db.setDatabaseName(path);
    if (!m_db.open()) {
        qCWarning(lcNextcloud) << "Cannot open upload database" << path << m_db.lastError().text();
        return false;
    }

    QSqlQuery query(m_db);
    const char *statements[] = {
        "CREATE TABLE IF NOT EXISTS accounts ("
        " account_id INTEGER PRIMARY KEY,"
        " active_since INTEGER NOT NULL)",
        "CREATE TABLE IF NOT EXISTS uploads ("
        " account_id INTEGER NOT NULL,"
        " local_path TEXT NOT NULL,"
        " size INTEGER NOT NULL,"
        " modified INTEGER NOT NULL,"
        " remote_path TEXT NOT NULL,"
        " uploaded INTEGER NOT NULL,"
        " PRIMARY KEY (account_id, local_path))"
    };
    for (const char *statement : statements) {
        if (!query.exec(QString::fromLatin1(statement))) {
            qCWarning(lcNextcloud) << "Cannot set up upload database:" << query.lastError().text();
            m_db.close();
            return false;
        }
    }
    return true;
}

bool UploadDatabase::isOpen() const
{
    return m_db.isOpen();
}

QDateTime UploadDatabase::activeSince(int accountId)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("SELECT active_since FROM accounts WHERE account_id = ?"));
    query.addBindValue(accountId);
    if (query.exec() && query.next()) {
        return QDateTime::fromMSecsSinceEpoch(query.value(0).toLongLong());
    }

    const QDateTime now = QDateTime::currentDateTimeUtc();
    QSqlQuery insert(m_db);
    insert.prepare(QStringLiteral("INSERT OR REPLACE INTO accounts (account_id, active_since) VALUES (?, ?)"));
    insert.addBindValue(accountId);
    insert.addBindValue(now.toMSecsSinceEpoch());
    if (!insert.exec()) {
        qCWarning(lcNextcloud) << "Cannot store camera upload start time:" << insert.lastError().text();
    }
    return now;
}

bool UploadDatabase::isUploaded(int accountId, const QString &localPath, qint64 size, const QDateTime &modified)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("SELECT size, modified FROM uploads WHERE account_id = ? AND local_path = ?"));
    query.addBindValue(accountId);
    query.addBindValue(localPath);
    if (!query.exec() || !query.next()) {
        return false;
    }
    return query.value(0).toLongLong() == size
            && query.value(1).toLongLong() == modified.toMSecsSinceEpoch();
}

bool UploadDatabase::markUploaded(int accountId, const QString &localPath, qint64 size,
                                  const QDateTime &modified, const QString &remotePath)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO uploads"
                                 " (account_id, local_path, size, modified, remote_path, uploaded)"
                                 " VALUES (?, ?, ?, ?, ?, ?)"));
    query.addBindValue(accountId);
    query.addBindValue(localPath);
    query.addBindValue(size);
    query.addBindValue(modified.toMSecsSinceEpoch());
    query.addBindValue(remotePath);
    query.addBindValue(QDateTime::currentDateTimeUtc().toMSecsSinceEpoch());
    if (!query.exec()) {
        qCWarning(lcNextcloud) << "Cannot record upload of" << localPath << query.lastError().text();
        return false;
    }
    return true;
}

bool UploadDatabase::removeAccount(int accountId)
{
    bool ok = true;
    const QString statements[] = {
        QStringLiteral("DELETE FROM uploads WHERE account_id = ?"),
        QStringLiteral("DELETE FROM accounts WHERE account_id = ?")
    };
    for (const QString &statement : statements) {
        QSqlQuery query(m_db);
        query.prepare(statement);
        query.addBindValue(accountId);
        if (!query.exec()) {
            qCWarning(lcNextcloud) << "Cannot remove camera upload data of account" << accountId
                                   << query.lastError().text();
            ok = false;
        }
    }
    return ok;
}
