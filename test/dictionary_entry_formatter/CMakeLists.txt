add_executable(dictionary_entry_formatter_test
  DictionaryEntryFormatterTest.cpp
  ${REPO_ROOT}/src/util/DictionaryEntryFormatter.cpp
)

target_link_libraries(dictionary_entry_formatter_test PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(dictionary_entry_formatter_test)
