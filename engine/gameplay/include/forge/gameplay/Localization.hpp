#pragma once

#include <string>
#include <unordered_map>

namespace forge::gameplay {

/// @brief UTF-8 string-table localization manager.
class Localization {
public:
    void RegisterTable(const std::string& languageCode,
                       std::unordered_map<std::string, std::string> entries);
    bool SetLanguage(const std::string& languageCode);
    [[nodiscard]] const std::string& CurrentLanguage() const { return m_currentLang; }

    /// @brief Returns localized string for @p key, or @p key itself if missing.
    [[nodiscard]] const std::string& Get(const std::string& key) const;

private:
    std::string m_currentLang{"en"};
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> m_tables;
};

} // namespace forge::gameplay
