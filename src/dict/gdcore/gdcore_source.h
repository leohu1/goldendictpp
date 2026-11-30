// gdcore 适配层：把 goldendict-ng 的 Dictionary::Class 包装成我们的 DictSource。
// 需要 gdcore.lib（上游构建产物）与上游头文件，编译由 CMake 的
// GDPP_WITH_GDCCORE 选项开启。
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "dict/dictsource.h"

// 用 goldendict-ng 的工厂批量接管一组词典文件（由上游按后缀分发格式）。
// indicesDir 是上游索引缓存目录（.idx），为空时使用应用数据目录。
std::vector<std::shared_ptr<DictSource>> makeGdcoreSources(const std::vector<std::string> &files,
                                                           const std::string &indicesDir);

// 打开单个词典文件（formatregistry 优先路径）。失败返回 nullptr 并写 error，
// 调用方应回退到内置解析器。
std::shared_ptr<DictSource> openGdcore(const QString &path, QString *error);

// Serves bres://<dictId>/<path> resources (MDD pictures, styles, scripts).
QByteArray gdcoreResource(const QString &dictId, const QString &name, QString *mime);
