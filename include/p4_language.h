#pragma once
#include <cstdint>
#include <cstring>

enum class P4Language : uint8_t { English, SimplifiedChinese };

inline const char* p4LanguageTag(P4Language language) {
  return language == P4Language::SimplifiedChinese ? "zh-CN" : "en";
}

// Old backups have no language. Unsupported tags also preserve the selection.
inline P4Language p4LanguageFromTag(const char* tag, P4Language fallback) {
  if (tag && std::strcmp(tag, "en") == 0) return P4Language::English;
  if (tag && std::strcmp(tag, "zh-CN") == 0) return P4Language::SimplifiedChinese;
  return fallback;
}
