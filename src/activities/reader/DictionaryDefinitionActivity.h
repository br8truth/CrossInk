#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Paged plain-text viewer for one dictionary definition. The definition is
// word-wrapped once on entry; each page renders spans of the original string,
// so no per-line copies are held.
class DictionaryDefinitionActivity final : public Activity {
 public:
  explicit DictionaryDefinitionActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string headword,
                                        std::string definition, std::string sourceName)
      : Activity("DictionaryDefinition", renderer, mappedInput),
        headword(std::move(headword)),
        definition(std::move(definition)),
        sourceName(std::move(sourceName)) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  // One wrapped display line: a byte span of `definition`. Wrapping keeps
  // lines under the screen width, so uint16_t length is ample.
  struct Line {
    uint32_t start;
    uint16_t len;
    uint8_t kindFlags;
    uint8_t gapBefore;
  };

  void wrapText();
  void wrapBlock(uint32_t start, uint32_t end, uint8_t kind, int fontId, int maxWidth);
  int measureSpan(int fontId, const char* text, size_t len, uint8_t style) const;
  void drawBody(int fontId, int x, int startY) const;

  const std::string headword;
  // Not const: onEnter() normalizes embedded NULs (StarDict multi-type
  // separators) to newlines so C-string APIs see the whole text.
  std::string definition;
  const std::string sourceName;
  std::vector<Line> lines;
  std::vector<uint32_t> pageStarts;
  char metadata[96] = {};
  int currentPage = 0;
  int totalPages = 1;
  int headerHeight = 0;
  ButtonNavigator buttonNavigator;
};
