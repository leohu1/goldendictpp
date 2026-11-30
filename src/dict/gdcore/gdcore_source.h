// gdcore 适配层（草案）：把上游 Dictionary::Class 包装成我们的 DictSource。
// 依赖上游头文件与 gdcore.lib；待主项目 CMake 引入后启用。
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "dict/dictsource.h"

class DictionaryClassSource; // pimpl，避免主项目 include 上游头

// 用 goldendict-ng 的工厂扫描一组词典文件（mdx / ifo / dsl / xdxf / dictd 由上游分发）。
// indicesDir 用于上游的索引缓存（.idx）。
std::vector<std::shared_ptr<DictSource>> makeGdcoreSources(const std::vector<std::string> &files,
                                                           const std::string &indicesDir);
