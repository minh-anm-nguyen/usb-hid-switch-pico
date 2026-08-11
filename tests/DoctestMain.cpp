// The single translation unit that instantiates the doctest runner and its
// entry point. Every other test file includes the header without this macro, so
// the framework is compiled exactly once for the whole suite.

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN

#include <doctest.h>
