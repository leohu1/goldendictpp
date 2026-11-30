// bres:// scheme handler: serves resources referenced by MDict articles
// (pictures, stylesheets, scripts) out of the dictionary engine.
#pragma once

#include <QWebEngineUrlSchemeHandler>

class QWebEngineUrlRequestJob;

class BresSchemeHandler : public QWebEngineUrlSchemeHandler
{
    Q_OBJECT

public:
    explicit BresSchemeHandler(QObject *parent = nullptr);

    void requestStarted(QWebEngineUrlRequestJob *job) override;
};
