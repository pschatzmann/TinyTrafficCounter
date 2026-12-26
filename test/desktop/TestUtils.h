#pragma once
// Minimal test helpers.

#include <stddef.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK_EQ(actual, expected)                                          \
  do {                                                                      \
    long a = (long)(actual), e = (long)(expected);                          \
    if (a != e) {                                                           \
      fprintf(stderr, "%s:%d: %s: %s is %ld, expected %ld\n", __FILE__,     \
              __LINE__, __func__, #actual, a, e);                           \
      failures++;                                                           \
    }                                                                       \
  } while (0)
#define CHECK(condition) CHECK_EQ(!!(condition), 1)

struct Test {
  const char *name;
  void (*run)();
};

/// Runs all tests, or only those named on the command line. Returns the exit
/// code.
template <size_t N>
int runTests(const Test (&tests)[N], int argc, char **argv) {
  int count = 0;
  for (const Test &test : tests) {
    bool selected = argc < 2;
    for (int i = 1; i < argc; i++) {
      if (strcmp(argv[i], test.name) == 0) selected = true;
    }
    if (!selected) continue;
    test.run();
    count++;
  }
  if (count == 0) {
    fprintf(stderr, "no such test\n");
    return 1;
  }
  if (failures == 0) printf("%d test(s) passed\n", count);
  return failures == 0 ? 0 : 1;
}
