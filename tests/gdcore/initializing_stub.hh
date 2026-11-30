// GoldenDict::Dictionary::Initializing 桩：只做回调，不依赖任何 UI
#pragma once
#include <string>
#include "dict/dictionary.hh"

class InitStub: public Dictionary::Initializing
{
public:
  void indexingDictionary( const std::string & ) noexcept override {}
  void loadingDictionary( const std::string & ) noexcept override {}
};
