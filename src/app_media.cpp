/*
 * Copyright (c) 2011-2015 BlackBerry Limited.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#include "applicationui.hpp"
#include "app_internal.hpp"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStringList>
#include <QUrl>
#include <QtGui/QDesktopServices>

QString ApplicationUI::storageUsageSummary() const
{
    struct Entry {
        const char *label;
        QString dir;
    };
    const Entry entries[] = {
        { "미디어 파일", tdlibFilesDir() },
        { "메시지 DB", QString::fromLatin1(kLogDir) + QString::fromLatin1("/tdlib-db") },
        { "섬네일", mediaThumbCacheDir() },
        { "아바타", avatarCacheDir() }
    };

    QString summary;
    for (unsigned int i = 0; i < sizeof(entries) / sizeof(entries[0]); ++i) {
        qint64 total = 0;
        QDirIterator it(entries[i].dir,
                QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            total += it.fileInfo().size();
        }
        if (!summary.isEmpty()) {
            summary += QString::fromLatin1("\n");
        }
        summary += QString::fromUtf8("%1: %2 MB")
                .arg(QString::fromUtf8(entries[i].label))
                .arg(QString::number(total / (1024.0 * 1024.0), 'f', 1));
    }
    return summary;
}

QString ApplicationUI::sendCurrentChatPhoto(const QString &pathOrSource, const QString &caption)
{
    return sendCurrentChatLocalMedia(pathOrSource, caption, QString::fromLatin1("sendphoto64"),
            QString::fromUtf8("사진을 전송 중입니다..."));
}

QString ApplicationUI::sendCurrentChatPhotoAlbum(const QStringList &pathOrSources, const QString &caption)
{
    if (pathOrSources.size() <= 0) {
        return QString::fromUtf8("보낼 사진을 선택해 주세요.");
    }
    if (pathOrSources.size() == 1) {
        return sendCurrentChatPhoto(pathOrSources.first(), caption);
    }
    if (m_currentChatId.isEmpty()) {
        return QString::fromUtf8("열린 대화방이 없습니다.");
    }
    if (!m_currentForumTopicId.isEmpty()) {
        return QString::fromUtf8("토픽에서는 현재 텍스트 메시지만 보낼 수 있습니다.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    if (!m_authorized) {
        setStatusText(QString::fromUtf8("로그인이 필요합니다."));
        return QString::fromUtf8("로그인이 필요합니다.");
    }

    QStringList encodedPaths;
    const int maxAlbumPhotos = qMin(pathOrSources.size(), kMaxAlbumItems);
    for (int i = 0; i < maxAlbumPhotos; ++i) {
        const QString path = localPathFromPathOrSource(pathOrSources.at(i));
        const QFileInfo fileInfo(path);
        if (path.isEmpty() || !fileInfo.exists() || !fileInfo.isFile()) {
            const QString message = QString::fromUtf8("선택한 사진을 찾을 수 없습니다.");
            appendLog(QString::fromLatin1("send album source missing: %1").arg(path));
            setStatusText(message);
            return message;
        }
        encodedPaths.append(QString::fromLatin1(fileInfo.absoluteFilePath().toUtf8().toBase64().constData()));
    }
    if (encodedPaths.size() < 2) {
        return QString::fromUtf8("묶음 전송에는 사진이 2장 이상 필요합니다.");
    }

    const QByteArray encodedCaption = caption.trimmed().toUtf8().toBase64();
    QString command = QString::fromLatin1("sendphotoalbum64 %1 %2")
            .arg(m_currentChatId, encodedPaths.join(QString::fromLatin1(",")));
    if (!caption.trimmed().isEmpty()) {
        command += QString::fromLatin1(" ") + QString::fromLatin1(encodedCaption.constData());
    }
    command += QLatin1Char('\n');

    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(100)) {
        const QString message = QString::fromUtf8("사진 묶음 전송 실패: %1").arg(m_backend->errorString());
        appendLog(message);
        setStatusText(message);
        return message;
    }

    appendLog(QString::fromLatin1("async send command: sendphotoalbum64 %1 count=%2")
            .arg(m_currentChatId).arg(encodedPaths.size()));
    return QString::fromLatin1("SEND_QUEUED");
}

QString ApplicationUI::sendCurrentChatFile(const QString &pathOrSource, const QString &caption)
{
    return sendCurrentChatLocalMedia(pathOrSource, caption, QString::fromLatin1("sendfile64"),
            QString::fromUtf8("파일을 전송 중입니다..."));
}

QString ApplicationUI::sendCurrentChatVideo(const QString &pathOrSource, const QString &caption)
{
    return sendCurrentChatLocalMedia(pathOrSource, caption, QString::fromLatin1("sendvideo64"),
            QString::fromUtf8("동영상을 전송 중입니다..."));
}

QString ApplicationUI::sendCurrentChatLocalMedia(const QString &pathOrSource, const QString &caption,
        const QString &commandName, const QString &busyMessage)
{
    const QString path = localPathFromPathOrSource(pathOrSource);
    if (path.isEmpty()) {
        return QString::fromUtf8("보낼 파일을 선택해 주세요.");
    }
    const QFileInfo fileInfo(path);
    if (!fileInfo.exists() || !fileInfo.isFile()) {
        const QString message = QString::fromUtf8("선택한 파일을 찾을 수 없습니다.");
        appendLog(QString::fromLatin1("send media source missing: %1").arg(path));
        setStatusText(message);
        return message;
    }
    if (m_currentChatId.isEmpty()) {
        return QString::fromUtf8("열린 대화방이 없습니다.");
    }
    if (!m_currentForumTopicId.isEmpty()) {
        return QString::fromUtf8("토픽에서는 현재 텍스트 메시지만 보낼 수 있습니다.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    if (!m_authorized) {
        setStatusText(QString::fromUtf8("로그인이 필요합니다."));
        return QString::fromUtf8("로그인이 필요합니다.");
    }

    const QByteArray encodedPath = fileInfo.absoluteFilePath().toUtf8().toBase64();
    const QByteArray encodedCaption = caption.trimmed().toUtf8().toBase64();
    QString command = QString::fromLatin1("%1 %2 %3")
            .arg(commandName)
            .arg(m_currentChatId)
            .arg(QString::fromLatin1(encodedPath.constData()));
    if (!caption.trimmed().isEmpty()) {
        command += QString::fromLatin1(" ") + QString::fromLatin1(encodedCaption.constData());
    }
    command += QLatin1Char('\n');

    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(100)) {
        const QString message = QString::fromUtf8("첨부 전송 실패: %1").arg(m_backend->errorString());
        appendLog(message);
        setStatusText(message);
        return message;
    }

    appendLog(QString::fromLatin1("async send command: %1 %2 <path> (%3)")
            .arg(commandName, m_currentChatId, busyMessage));
    return QString::fromLatin1("SEND_QUEUED");
}

QString ApplicationUI::downloadMediaFile(const QString &fileId)
{
    const QString trimmedFileId = fileId.trimmed();
    if (trimmedFileId.isEmpty()) {
        return QString::fromUtf8("다운로드할 파일 정보가 없습니다.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    if (!m_authorized) {
        setStatusText(QString::fromUtf8("로그인이 필요합니다."));
        return QString::fromUtf8("로그인이 필요합니다.");
    }

    const QString command = QString("download %1\n").arg(trimmedFileId);
    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(100)) {
        const QString message = QString::fromUtf8("파일 다운로드 요청 실패: %1").arg(m_backend->errorString());
        appendLog(message);
        setStatusText(message);
        return message;
    }

    if (!m_requestedMediaFileIds.contains(trimmedFileId)) {
        m_requestedMediaFileIds.append(trimmedFileId);
    }
    appendLog(QString("async send command: download %1 (manual media)").arg(trimmedFileId));
    setStatusText(QString::fromUtf8("파일 다운로드를 시작했습니다."));
    return QString::fromUtf8("파일 다운로드를 시작했습니다.");
}

QString ApplicationUI::downloadMediaFileTo(const QString &fileId, const QString &destinationPathOrUrl)
{
    const QString trimmedFileId = fileId.trimmed();
    const QString destinationPath = localPathFromPathOrSource(destinationPathOrUrl);
    if (trimmedFileId.isEmpty() || destinationPath.isEmpty()) {
        return QString::fromUtf8("저장할 파일 정보가 없습니다.");
    }

    const QString cachedSource = m_mediaFileSources.value(trimmedFileId);
    if (!cachedSource.isEmpty() && localPathExistsFromSource(cachedSource)) {
        return copyMediaFileTo(cachedSource, destinationPath);
    }

    m_pendingMediaSavePaths.insert(trimmedFileId, destinationPath);
    const QString result = downloadMediaFile(trimmedFileId);
    if (result == QString::fromUtf8("파일 다운로드를 시작했습니다.")) {
        const QString message = QString::fromUtf8("다운로드 중입니다. 완료되면 선택한 위치에 저장합니다.");
        setStatusText(message);
        appendLog(QString::fromLatin1("pending media save: file=%1 dest=%2")
                .arg(trimmedFileId, destinationPath));
        return message;
    }

    m_pendingMediaSavePaths.remove(trimmedFileId);
    return result;
}

QString ApplicationUI::copyMediaFileTo(const QString &sourcePathOrUrl, const QString &destinationPathOrUrl)
{
    const QString sourcePath = localPathFromPathOrSource(sourcePathOrUrl);
    const QString destinationPath = localPathFromPathOrSource(destinationPathOrUrl);
    if (sourcePath.isEmpty() || destinationPath.isEmpty()) {
        return QString::fromUtf8("저장할 파일 정보가 없습니다.");
    }

    const QFileInfo sourceInfo(sourcePath);
    if (!sourceInfo.exists()) {
        const QString message = QString::fromUtf8("파일이 아직 다운로드되지 않았습니다.");
        appendLog(QString::fromLatin1("copy media source missing: %1").arg(sourcePath));
        setStatusText(message);
        return message;
    }

    const QFileInfo destinationInfo(destinationPath);
    QDir().mkpath(destinationInfo.absolutePath());
    if (destinationInfo.exists() && !QFile::remove(destinationInfo.absoluteFilePath())) {
        const QString message = QString::fromUtf8("기존 파일을 덮어쓸 수 없습니다.");
        appendLog(QString::fromLatin1("copy media remove failed: %1").arg(destinationInfo.absoluteFilePath()));
        setStatusText(message);
        return message;
    }

    if (!QFile::copy(sourceInfo.absoluteFilePath(), destinationInfo.absoluteFilePath())) {
        const QString message = QString::fromUtf8("파일 저장에 실패했습니다.");
        appendLog(QString::fromLatin1("copy media failed: %1 -> %2")
                .arg(sourceInfo.absoluteFilePath()).arg(destinationInfo.absoluteFilePath()));
        setStatusText(message);
        return message;
    }

    const QString message = QString::fromUtf8("저장 완료: %1").arg(destinationInfo.absoluteFilePath());
    appendLog(QString::fromLatin1("copy media saved: %1 -> %2")
            .arg(sourceInfo.absoluteFilePath()).arg(destinationInfo.absoluteFilePath()));
    setStatusText(message);
    return message;
}

QString ApplicationUI::openLocalFile(const QString &pathOrSource)
{
    const QString path = localPathFromPathOrSource(pathOrSource);
    if (path.isEmpty()) {
        return QString::fromUtf8("열 파일 정보가 없습니다.");
    }

    const QFileInfo info(path);
    if (!info.exists()) {
        const QString message = QString::fromUtf8("파일이 아직 다운로드되지 않았습니다.");
        appendLog(QString::fromLatin1("open local file missing: %1").arg(path));
        setStatusText(message);
        return message;
    }

    const bool opened = QDesktopServices::openUrl(QUrl::fromLocalFile(info.absoluteFilePath()));
    if (!opened) {
        const QString message = QString::fromUtf8("이 파일을 열 수 없습니다.");
        appendLog(QString::fromLatin1("open local file failed: %1").arg(info.absoluteFilePath()));
        setStatusText(message);
        return message;
    }

    appendLog(QString::fromLatin1("open local file: %1").arg(info.absoluteFilePath()));
    setStatusText(QString::fromUtf8("파일을 여는 중입니다..."));
    return QString::fromUtf8("파일을 여는 중입니다...");
}
