#include "forge/gameplay/Localization.hpp"

namespace forge::gameplay {

void Localization::RegisterTable(const std::string& languageCode,
                                 std::unordered_map<std::string, std::string> entries) {
    m_tables[languageCode] = std::move(entries);
}

bool Localization::SetLanguage(const std::string& languageCode) {
    if (m_tables.find(languageCode) == m_tables.end()) {
        return false;
    }
    m_currentLang = languageCode;
    return true;
}

const std::string& Localization::Get(const std::string& key) const {
    const auto langIt = m_tables.find(m_currentLang);
    if (langIt != m_tables.end()) {
        const auto entryIt = langIt->second.find(key);
        if (entryIt != langIt->second.end()) {
            return entryIt->second;
        }
    }
    return key;
}

} // namespace forge::gameplay
