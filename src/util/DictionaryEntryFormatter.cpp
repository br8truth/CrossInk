#include "DictionaryEntryFormatter.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace DictionaryEntryFormatter {
namespace {

bool asciiEquals(const char* left, const char* right) {
  while (*left && *right) {
    if (std::tolower(static_cast<unsigned char>(*left)) != std::tolower(static_cast<unsigned char>(*right))) {
      return false;
    }
    left++;
    right++;
  }
  return *left == '\0' && *right == '\0';
}

void trimMetadata(char* output, size_t& length) {
  while (length > 0 && (output[length - 1] == ' ' || output[length - 1] == '-' || output[length - 1] == ',')) length--;
  output[length] = '\0';
}

void appendMetadataSpan(char* output, size_t capacity, size_t& length, const char* input, size_t inputLength,
                        bool pronunciation) {
  bool pendingSpace = false;
  bool pendingSyllableBreak = false;
  bool wroteContent = false;
  for (size_t i = 0; i < inputLength && length + 1 < capacity; i++) {
    const unsigned char c = static_cast<unsigned char>(input[i]);
    if (c == '{' || c == '}' || c == '\\') continue;
    if (pronunciation && (c == '"' || c == '*' || c == '`')) {
      pendingSyllableBreak = length > 0 && output[length - 1] != '-';
      continue;
    }
    if (std::isspace(c)) {
      pendingSpace = length > 0;
      continue;
    }
    if (!pronunciation && !wroteContent && (c == ',' || c == ';')) continue;
    if (pendingSpace && length > 0 && output[length - 1] != ' ' && length + 1 < capacity) output[length++] = ' ';
    pendingSpace = false;
    if (pendingSyllableBreak && length > 0 && output[length - 1] != '-' && length + 1 < capacity)
      output[length++] = '-';
    pendingSyllableBreak = false;
    output[length++] = static_cast<char>(c);
    wroteContent = true;
  }
  trimMetadata(output, length);
}

void appendParagraphBreak(char* data, size_t& write) {
  while (write > 0 && data[write - 1] == ' ') write--;
  if (write > 0 && data[write - 1] != '\n') data[write++] = '\n';
}

// Webster source files are hard-wrapped. Single line breaks are therefore
// spaces, while blank lines separate semantic blocks such as senses, quotes,
// notes, and synonym groups. Output is never longer than input.
void normalizeBodyInPlace(std::string& definition) {
  if (definition.empty()) return;
  char* data = definition.data();
  const size_t size = definition.size();
  size_t read = 0;
  size_t write = 0;
  bool pendingSpace = false;

  while (read < size) {
    const char c = data[read];
    if (c == FIELD_SEPARATOR) {
      appendParagraphBreak(data, write);
      pendingSpace = false;
      read++;
      continue;
    }

    if (c == '\n') {
      size_t cursor = read;
      size_t breakCount = 0;
      while (cursor < size) {
        if (data[cursor] == '\n') {
          breakCount++;
          cursor++;
          continue;
        }
        if (data[cursor] == ' ' || data[cursor] == '\t' || data[cursor] == '\r') {
          cursor++;
          continue;
        }
        break;
      }
      if (breakCount >= 2)
        appendParagraphBreak(data, write);
      else
        pendingSpace = write > 0 && data[write - 1] != '\n';
      read = cursor;
      continue;
    }

    if (c == '\r' || c == '\t' || c == ' ') {
      pendingSpace = write > 0 && data[write - 1] != '\n';
      read++;
      continue;
    }

    if (c == '{' || c == '}' || c == '\\') {
      read++;
      continue;
    }

    if ((c == '`' && read + 1 < size && data[read + 1] == '`') ||
        (c == '\'' && read + 1 < size && data[read + 1] == '\'')) {
      if (pendingSpace && write > 0 && data[write - 1] != '\n') data[write++] = ' ';
      pendingSpace = false;
      data[write++] = '"';
      read += 2;
      continue;
    }

    if (pendingSpace && write > 0 && data[write - 1] != '\n') data[write++] = ' ';
    pendingSpace = false;
    data[write++] = c;
    read++;
  }

  while (write > 0 && (data[write - 1] == ' ' || data[write - 1] == '\n')) write--;
  definition.resize(write);
}

}  // namespace

bool formatWebsterEntry(std::string& definition, const std::string& headword, char* metadata,
                        const size_t metadataCapacity) {
  if (metadata && metadataCapacity > 0) metadata[0] = '\0';
  if (definition.empty()) return false;

  const size_t firstLineEnd = definition.find('\n');
  const size_t headerLimit = firstLineEnd == std::string::npos ? definition.size() : firstLineEnd;
  const size_t firstSlash = definition.find('\\');
  if (firstSlash == std::string::npos || firstSlash == 0 || firstSlash >= headerLimit) return false;
  const size_t secondSlash = definition.find('\\', firstSlash + 1);
  if (secondSlash == std::string::npos || secondSlash >= headerLimit) return false;

  size_t suffixStart = secondSlash + 1;
  while (suffixStart < headerLimit && std::isspace(static_cast<unsigned char>(definition[suffixStart]))) suffixStart++;
  // GCIDE adds a second, encoded pronunciation in parentheses after the
  // backslash pronunciation. Hide that machine-oriented spelling and keep
  // the following part-of-speech metadata.
  if (suffixStart < headerLimit && definition[suffixStart] == '(') {
    const size_t pronunciationEnd = definition.find(')', suffixStart + 1);
    if (pronunciationEnd < headerLimit) suffixStart = pronunciationEnd + 1;
  }

  if (metadata && metadataCapacity > 0) {
    size_t length = 0;
    const bool pronunciationIsEncoded = definition.find('[', firstSlash + 1) < secondSlash;
    if (!pronunciationIsEncoded) {
      appendMetadataSpan(metadata, metadataCapacity, length, definition.data() + firstSlash + 1,
                         secondSlash - firstSlash - 1, true);
      if (asciiEquals(metadata, headword.c_str())) {
        length = 0;
        metadata[0] = '\0';
      }
    }

    const size_t etymologyStart = definition.find('[', suffixStart);
    const size_t suffixEnd = std::min(headerLimit, etymologyStart == std::string::npos ? headerLimit : etymologyStart);
    if (suffixEnd > suffixStart) {
      if (length > 0 && length + 3 < metadataCapacity) {
        memcpy(metadata + length, " | ", 3);
        length += 3;
        metadata[length] = '\0';
      }
      appendMetadataSpan(metadata, metadataCapacity, length, definition.data() + suffixStart, suffixEnd - suffixStart,
                         false);
    }
  }

  size_t headerEnd = firstLineEnd == std::string::npos ? definition.size() : firstLineEnd + 1;
  const size_t etymologyStart = definition.find('[', suffixStart);
  if (etymologyStart < headerLimit) {
    const size_t etymologyEnd = definition.find(']', etymologyStart + 1);
    if (etymologyEnd != std::string::npos && etymologyEnd - etymologyStart <= 2048) {
      const size_t followingLine = definition.find('\n', etymologyEnd + 1);
      headerEnd = followingLine == std::string::npos ? definition.size() : followingLine + 1;
    }
  }

  definition.erase(0, headerEnd);
  normalizeBodyInPlace(definition);
  return true;
}

}  // namespace DictionaryEntryFormatter
