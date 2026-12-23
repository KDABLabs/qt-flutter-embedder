# Instructions for contributing patches

## Tests
  - PRs should have tests, and if a bug fix then it should contain a regression test
  - Regression tests should come in a separate commit than the fix (in the same PR)
  - The test should fail without the fix and pass with the fix. The test should have a QEXPECT_FAIL and the fix should remove the QEXPECT_FAIL.
  - Each test function should have a `// <ID>` comment with the feature it verifies, from TRACEABILITY.md
  - Run them with `cmake --build build-dev && ctest --test-dir build-dev`. Needs `xvfb-run`, otherwise the Flutter tests are silently left out of ctest.

## Other
  - Don't forget to update TRACEABILITY.md when a feature is added or its status changes
  - Bugs and known issues go in PLAN.md, tick them when fixed

## record blockers due to bugs in 3rdparty/flutter

