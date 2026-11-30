// Article hyperlink resolution, shared by the QML view and the link diagnostics.
#pragma once

#include <QString>
#include <QVariantMap>

namespace LinkUtils {

// { action: "word"|"anchor"|"external"|"audio"|"ignore", word, anchor, url }
QVariantMap resolve(const QString &url);

} // namespace LinkUtils
