#include "bres_scheme_handler.h"

#include <QBuffer>
#include <cstdio>
#include <QUrl>
#include <QWebEngineUrlRequestJob>

#include "gdcore_source.h"

BresSchemeHandler::BresSchemeHandler(QObject *parent)
    : QWebEngineUrlSchemeHandler(parent)
{
}

void BresSchemeHandler::requestStarted(QWebEngineUrlRequestJob *job)
{
    // bres://<dictId>/<relative path>
    const QUrl url = job->requestUrl();
    const QString dictId = url.host();
    QString path = url.path(QUrl::FullyDecoded);
    while (path.startsWith(QLatin1Char('/')))
        path.remove(0, 1);

    QString mime;
    QByteArray data = gdcoreResource(dictId, path, &mime);
    if (data.isEmpty() && !path.isEmpty())
        data = gdcoreResource(dictId, QLatin1Char('/') + path, &mime);

    if (data.isEmpty()) {
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }

    auto *buffer = new QBuffer(job);
    buffer->setData(data);
    buffer->open(QIODevice::ReadOnly);
    job->reply(mime.toUtf8(), buffer);
}
