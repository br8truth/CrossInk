#pragma once

#include <cstddef>
#include <string>

namespace DictionaryEntryFormatter {

// StarDict uses NUL between fields in multi-type entries. The definition
// activity replaces NUL with this marker before HTML conversion so the
// formatter can preserve it as a paragraph boundary.
constexpr char FIELD_SEPARATOR = '\x1e';

// Recognize and clean the plain-text Webster 1913 entry format. The body is
// normalized in place so formatting never needs a second definition-sized
// allocation. Returns false without modifying the input when the entry does
// not have Webster's "Headword \\pronunciation\\ part-of-speech" header.
bool formatWebsterEntry(std::string& definition, const std::string& headword, char* metadata, size_t metadataCapacity);

}  // namespace DictionaryEntryFormatter
