#include "DictionaryDefinitionActivity.h"

#include <EpdFontFamily.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/DictionaryEntryFormatter.h"
#include "util/HtmlToPlainText.h"

namespace {

constexpr size_t MAX_LINE_BYTES = 191;
constexpr int SIDE_PADDING = 24;
constexpr int HANGING_INDENT = 18;
constexpr int QUOTE_INDENT = 22;
constexpr int CALLOUT_INDENT = 10;
constexpr int PARAGRAPH_GAP = 7;
constexpr int QUOTE_GAP = 4;
constexpr int HEADER_BOTTOM_GAP = 8;

constexpr uint8_t PARAGRAPH_START = 0x80;
constexpr uint8_t KIND_MASK = 0x0f;

enum BlockKind : uint8_t { BODY = 0, SENSE = 1, QUOTE = 2, NOTE = 3, SYNONYM = 4, HEADING = 5 };

bool startsWithIgnoringCase(const char* text, const size_t len, const char* prefix) {
  const size_t prefixLen = strlen(prefix);
  if (len < prefixLen) return false;
  for (size_t i = 0; i < prefixLen; i++) {
    if (std::tolower(static_cast<unsigned char>(text[i])) != std::tolower(static_cast<unsigned char>(prefix[i]))) {
      return false;
    }
  }
  return true;
}

bool containsDoubleDash(const char* text, const size_t len) {
  for (size_t i = 1; i < len; i++) {
    if (text[i - 1] == '-' && text[i] == '-') return true;
  }
  return false;
}

BlockKind classifyBlock(const char* text, const size_t len) {
  size_t digit = 0;
  while (digit < len && std::isdigit(static_cast<unsigned char>(text[digit]))) digit++;
  if (digit > 0 && digit < len && text[digit] == '.') return SENSE;
  if (startsWithIgnoringCase(text, len, "Note:")) return NOTE;
  if (startsWithIgnoringCase(text, len, "Syn:") || startsWithIgnoringCase(text, len, "Synonyms:")) return SYNONYM;
  if (startsWithIgnoringCase(text, len, "Example:") || (len > 0 && text[0] == '"') || containsDoubleDash(text, len)) {
    return QUOTE;
  }
  if (len <= 32) {
    bool hasLetter = false;
    bool allUpper = true;
    for (size_t i = 0; i < len; i++) {
      const unsigned char c = text[i];
      if (std::isalpha(c)) {
        hasLetter = true;
        if (std::islower(c)) allUpper = false;
      }
    }
    if (hasLetter && allUpper) return HEADING;
  }
  return BODY;
}

EpdFontFamily::Style styleForKind(const BlockKind kind) {
  if (kind == HEADING) return EpdFontFamily::BOLD;
  return kind == QUOTE || kind == NOTE || kind == SYNONYM ? EpdFontFamily::ITALIC : EpdFontFamily::REGULAR;
}

int indentForKind(const BlockKind kind, const bool firstLine) {
  if (kind == QUOTE) return QUOTE_INDENT;
  if (kind == NOTE || kind == SYNONYM) return CALLOUT_INDENT;
  if (kind == SENSE && !firstLine) return HANGING_INDENT;
  return 0;
}

uint8_t gapForKind(const BlockKind kind) { return kind == QUOTE ? QUOTE_GAP : PARAGRAPH_GAP; }

const char* sourceLabel(const std::string& sourceName) {
  if (sourceName == "gcide") return "GCIDE";
  if (sourceName == "wiktionary-reader") return "Wiktionary";
  if (sourceName == "open-english-wordnet") return "WordNet";
  if (sourceName == "webster-1913") return "Webster";
  return sourceName.c_str();
}

}  // namespace

void DictionaryDefinitionActivity::onEnter() {
  Activity::onEnter();
  // Preserve StarDict field boundaries through the HTML-to-text conversion.
  std::replace(definition.begin(), definition.end(), '\0', DictionaryEntryFormatter::FIELD_SEPARATOR);
  definition = htmlToPlainText(definition);
  if (!DictionaryEntryFormatter::formatWebsterEntry(definition, headword, metadata, sizeof(metadata))) {
    std::replace(definition.begin(), definition.end(), DictionaryEntryFormatter::FIELD_SEPARATOR, '\n');
  }
  wrapText();
  requestUpdate();
}

int DictionaryDefinitionActivity::measureSpan(const int fontId, const char* text, size_t len,
                                              const uint8_t style) const {
  char buf[MAX_LINE_BYTES + 1];
  len = std::min(len, MAX_LINE_BYTES);
  memcpy(buf, text, len);
  buf[len] = '\0';
  return renderer.getTextAdvanceX(fontId, buf, static_cast<EpdFontFamily::Style>(style));
}

void DictionaryDefinitionActivity::wrapBlock(const uint32_t start, const uint32_t end, const uint8_t rawKind,
                                             const int fontId, const int maxWidth) {
  const auto kind = static_cast<BlockKind>(rawKind);
  const auto style = styleForKind(kind);
  const int contentWidth = std::max(1, maxWidth - indentForKind(kind, false));
  const int spaceWidth = renderer.getSpaceWidth(fontId, style);
  const char* text = definition.c_str();
  uint32_t lineStart = start;
  uint32_t lineEnd = start;
  int lineWidth = 0;
  bool firstLine = true;

  const auto flushLine = [&](const uint32_t nextStart) {
    lines.push_back({lineStart, static_cast<uint16_t>(lineEnd - lineStart),
                     static_cast<uint8_t>(rawKind | (firstLine ? PARAGRAPH_START : 0)),
                     static_cast<uint8_t>(firstLine && !lines.empty() ? gapForKind(kind) : 0)});
    firstLine = false;
    lineStart = nextStart;
    lineEnd = nextStart;
    lineWidth = 0;
  };

  uint32_t i = start;
  while (i < end) {
    while (i < end && std::isspace(static_cast<unsigned char>(text[i]))) i++;
    if (i >= end) break;

    const uint32_t tokenStart = i;
    while (i < end && !std::isspace(static_cast<unsigned char>(text[i])) && i - tokenStart < MAX_LINE_BYTES) i++;
    while (i - tokenStart > 1 && (static_cast<unsigned char>(text[i]) & 0xc0) == 0x80) i--;
    const uint32_t tokenLen = i - tokenStart;
    const int tokenWidth = measureSpan(fontId, text + tokenStart, tokenLen, style);

    if (lineEnd == lineStart) {
      lineStart = tokenStart;
      lineEnd = tokenStart + tokenLen;
      lineWidth = tokenWidth;
    } else if (lineWidth + spaceWidth + tokenWidth <= contentWidth && tokenStart + tokenLen - lineStart <= UINT16_MAX) {
      lineEnd = tokenStart + tokenLen;
      lineWidth += spaceWidth + tokenWidth;
    } else {
      flushLine(tokenStart);
      lineEnd = tokenStart + tokenLen;
      lineWidth = tokenWidth;
    }

    while (lineWidth > contentWidth && lineEnd - lineStart > 1) {
      const uint32_t len = lineEnd - lineStart;
      uint32_t lastFit = 0;
      for (uint32_t fit = 1; fit <= len; fit++) {
        if (fit == len || (static_cast<unsigned char>(text[lineStart + fit]) & 0xc0) != 0x80) {
          if (measureSpan(fontId, text + lineStart, fit, style) > contentWidth) break;
          lastFit = fit;
        }
      }
      if (lastFit == 0) {
        lastFit = 1;
        while (lastFit < len && (static_cast<unsigned char>(text[lineStart + lastFit]) & 0xc0) == 0x80) lastFit++;
      }
      const uint32_t rest = lineStart + lastFit;
      lineEnd = rest;
      flushLine(rest);
      lineEnd = rest + (len - lastFit);
      lineWidth = measureSpan(fontId, text + lineStart, lineEnd - lineStart, style);
    }
  }
  if (lineEnd > lineStart) flushLine(end);
}

void DictionaryDefinitionActivity::wrapText() {
  static_assert(sizeof(Line) == 8, "Dictionary line records must stay compact");
  lines.clear();
  pageStarts.clear();
  // One allocation per vector for the activity lifetime. A 64 KB worst-case
  // entry reserves about 16 KB of 8-byte line records; pageStarts stays tiny.
  lines.reserve(definition.size() / 32 + 8);
  pageStarts.reserve(definition.size() / 512 + 2);

  const int fontId = SETTINGS.getReaderFontId();
  renderer.ensureSdCardFontReady(fontId, definition.c_str(), 0x07 /* REGULAR | BOLD | ITALIC */);

  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto orientation = renderer.getOrientation();
  const bool isLandscape = orientation == GfxRenderer::Orientation::LandscapeClockwise ||
                           orientation == GfxRenderer::Orientation::LandscapeCounterClockwise;
  const bool isInverted = orientation == GfxRenderer::Orientation::PortraitInverted;
  const int hintGutterWidth = isLandscape ? metrics.sideButtonHintsWidth : 0;
  const int maxWidth = renderer.getScreenWidth() - hintGutterWidth - 2 * SIDE_PADDING;

  const int naturalHeaderHeight = metrics.topPadding + renderer.getLineHeight(UI_12_FONT_ID) + HEADER_BOTTOM_GAP +
                                  (metadata[0] ? renderer.getLineHeight(UI_10_FONT_ID) + 3 : 0);
  headerHeight = std::max(metrics.headerHeight, naturalHeaderHeight);
  const int contentY = isInverted ? metrics.buttonHintsHeight : 0;
  const int bodyHeight = std::max(
      1, renderer.getScreenHeight() - contentY - headerHeight - metrics.buttonHintsHeight - metrics.verticalSpacing);

  uint32_t blockStart = 0;
  const uint32_t size = static_cast<uint32_t>(definition.size());
  while (blockStart < size) {
    while (blockStart < size && (definition[blockStart] == '\n' || definition[blockStart] == ' ')) blockStart++;
    if (blockStart >= size) break;
    uint32_t blockEnd = blockStart;
    while (blockEnd < size && definition[blockEnd] != '\n') blockEnd++;
    while (blockEnd > blockStart && definition[blockEnd - 1] == ' ') blockEnd--;
    const auto kind = classifyBlock(definition.c_str() + blockStart, blockEnd - blockStart);
    wrapBlock(blockStart, blockEnd, kind, fontId, maxWidth);
    blockStart = blockEnd + 1;
  }

  pageStarts.push_back(0);
  const int lineHeight = renderer.getLineHeight(fontId);
  int usedHeight = 0;
  for (uint32_t i = 0; i < lines.size(); i++) {
    const int gap = usedHeight == 0 ? 0 : lines[i].gapBefore;
    const int required = gap + lineHeight;
    if (usedHeight > 0 && usedHeight + required > bodyHeight) {
      pageStarts.push_back(i);
      usedHeight = lineHeight;
    } else {
      usedHeight += required;
    }
  }

  totalPages = std::max(1, static_cast<int>(pageStarts.size()));
  currentPage = 0;
}

void DictionaryDefinitionActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }

  buttonNavigator.onNext([this] {
    if (currentPage + 1 < totalPages) {
      currentPage++;
      requestUpdate();
    }
  });

  buttonNavigator.onPrevious([this] {
    if (currentPage > 0) {
      currentPage--;
      requestUpdate();
    }
  });
}

void DictionaryDefinitionActivity::drawBody(const int fontId, const int x, const int startY) const {
  if (lines.empty()) return;
  const int lineHeight = renderer.getLineHeight(fontId);
  const uint32_t firstLine = pageStarts[currentPage];
  const uint32_t lastLine = currentPage + 1 < totalPages ? pageStarts[currentPage + 1] : lines.size();
  char buf[MAX_LINE_BYTES + 1];
  int y = startY;

  for (uint32_t i = firstLine; i < lastLine; i++) {
    const auto& line = lines[i];
    if (i > firstLine) y += line.gapBefore;
    const auto kind = static_cast<BlockKind>(line.kindFlags & KIND_MASK);
    const bool firstInParagraph = (line.kindFlags & PARAGRAPH_START) != 0;
    const int indent = indentForKind(kind, firstInParagraph);
    const size_t len = std::min(static_cast<size_t>(line.len), MAX_LINE_BYTES);
    memcpy(buf, definition.c_str() + line.start, len);
    buf[len] = '\0';

    if (kind == QUOTE) renderer.drawLine(x + 7, y + 1, x + 7, y + lineHeight - 3, 2, true);
    renderer.drawText(fontId, x + indent, y, buf, true, styleForKind(kind));
    y += lineHeight;
  }
}

void DictionaryDefinitionActivity::render(RenderLock&&) {
  renderer.clearScreen();

  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto orientation = renderer.getOrientation();
  const bool isLandscapeCw = orientation == GfxRenderer::Orientation::LandscapeClockwise;
  const bool isLandscapeCcw = orientation == GfxRenderer::Orientation::LandscapeCounterClockwise;
  const bool isInverted = orientation == GfxRenderer::Orientation::PortraitInverted;
  const int hintGutterWidth = (isLandscapeCw || isLandscapeCcw) ? metrics.sideButtonHintsWidth : 0;
  const int contentX = isLandscapeCw ? hintGutterWidth : 0;
  const int contentWidth = renderer.getScreenWidth() - hintGutterWidth;
  const int contentY = isInverted ? metrics.buttonHintsHeight : 0;

  const int headerY = contentY + metrics.topPadding + 4;
  renderer.drawText(UI_12_FONT_ID, contentX + SIDE_PADDING, headerY, headword.c_str(), true, EpdFontFamily::BOLD);
  const char* visibleSource = sourceLabel(sourceName);
  const int sourceWidth = renderer.getTextWidth(UI_10_FONT_ID, visibleSource, EpdFontFamily::BOLD);
  renderer.drawText(UI_10_FONT_ID, contentX + contentWidth - SIDE_PADDING - sourceWidth, headerY, visibleSource, true,
                    EpdFontFamily::BOLD);
  if (metadata[0]) {
    renderer.drawText(UI_10_FONT_ID, contentX + SIDE_PADDING, headerY + renderer.getLineHeight(UI_12_FONT_ID) + 3,
                      metadata, true, EpdFontFamily::ITALIC);
  }

  if (totalPages > 1) {
    char counter[16];
    snprintf(counter, sizeof(counter), "%d/%d", currentPage + 1, totalPages);
    const int counterWidth = renderer.getTextWidth(UI_10_FONT_ID, counter);
    renderer.drawText(UI_10_FONT_ID, contentX + contentWidth - SIDE_PADDING - counterWidth,
                      headerY + renderer.getLineHeight(UI_12_FONT_ID) + 3, counter);
  }

  const int dividerY = contentY + headerHeight - 5;
  renderer.drawLine(contentX + SIDE_PADDING, dividerY, contentX + contentWidth - SIDE_PADDING, dividerY, true);

  const int fontId = SETTINGS.getReaderFontId();
  const int bodyStartY = contentY + headerHeight;
  auto* fcm = renderer.getFontCacheManager();
  auto scope = fcm->createPrewarmScope();
  drawBody(fontId, contentX + SIDE_PADDING, bodyStartY);
  scope.endScanAndPrewarm();
  drawBody(fontId, contentX + SIDE_PADDING, bodyStartY);

  const auto labels =
      mappedInput.mapLabels(tr(STR_BACK), "", (currentPage > 0 ? "<" : ""), (currentPage + 1 < totalPages ? ">" : ""));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
