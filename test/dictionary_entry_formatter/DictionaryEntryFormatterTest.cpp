#include <gtest/gtest.h>

#include <string>

#include "src/util/DictionaryEntryFormatter.h"

TEST(DictionaryEntryFormatter, CleansWebsterHeaderAndParagraphs) {
  std::string definition =
      "Beautiful \\Beau\"ti*ful\\, a.\n"
      "   Having the qualities which constitute beauty; pleasing to the\n"
      "   sight or the mind.\n\n"
      "         A circle is more beautiful than a square. --Lord Kames.\n\n"
      "   Syn: Handsome; elegant; {lovely}; fair.";
  char metadata[96] = {};

  ASSERT_TRUE(DictionaryEntryFormatter::formatWebsterEntry(definition, "Beautiful", metadata, sizeof(metadata)));
  EXPECT_STREQ(metadata, "Beau-ti-ful | a.");
  EXPECT_EQ(definition,
            "Having the qualities which constitute beauty; pleasing to the sight or the mind.\n"
            "A circle is more beautiful than a square. --Lord Kames.\n"
            "Syn: Handsome; elegant; lovely; fair.");
}

TEST(DictionaryEntryFormatter, RemovesMultilineEtymologyFromDefinitionBody) {
  std::string definition =
      "Love \\Love\\, n. [OE. love, luve, AS. lufe; akin to E.\n"
      "   lief, believe, L. lubet. See {Lief}.]\n"
      "   1. A feeling of strong attachment induced by that which\n"
      "      delights or commands admiration.\n\n"
      "   2. Devoted attachment to another.";
  char metadata[96] = {};

  ASSERT_TRUE(DictionaryEntryFormatter::formatWebsterEntry(definition, "Love", metadata, sizeof(metadata)));
  EXPECT_STREQ(metadata, "n.");
  EXPECT_EQ(definition,
            "1. A feeling of strong attachment induced by that which delights or commands admiration.\n"
            "2. Devoted attachment to another.");
}

TEST(DictionaryEntryFormatter, HidesGcideEncodedPronunciation) {
  std::string definition =
      "Beautiful \\Beau\"ti*ful\\ (b[=u]\"t[i^]*f[.u]l), a.\n"
      "   Having the qualities which constitute beauty; pleasing to the\n"
      "   sight or the mind.\n"
      "   [1913 Webster]";
  char metadata[96] = {};

  ASSERT_TRUE(DictionaryEntryFormatter::formatWebsterEntry(definition, "Beautiful", metadata, sizeof(metadata)));
  EXPECT_STREQ(metadata, "Beau-ti-ful | a.");
  EXPECT_EQ(definition,
            "Having the qualities which constitute beauty; pleasing to the sight or the mind. [1913 Webster]");
}

TEST(DictionaryEntryFormatter, LeavesUnknownDictionaryFormatsUntouched) {
  std::string definition = "noun\nA concise modern definition.";
  const std::string original = definition;
  char metadata[96] = {};

  EXPECT_FALSE(DictionaryEntryFormatter::formatWebsterEntry(definition, "example", metadata, sizeof(metadata)));
  EXPECT_EQ(definition, original);
  EXPECT_STREQ(metadata, "");
}
