# Contributing to MP3 Tag Reader and Editor

Contributions, bug reports, and feature requests are welcome.

## Development Setup

Requirements:
- A C11-compatible compiler (`gcc`, `clang`, or `MSVC`)
- `make` or `cmake` (3.14+)
- Python 3 (for running the end-to-end test suite and fixture generator)

## Coding Standards

- Write strictly portable **ISO C11** with zero external library dependencies.
- All builds must compile cleanly with `-Wall -Wextra -Wpedantic -Werror` (or `/W4 /WX` on MSVC).
- Open all media files in binary mode (`"rb"` / `"wb"`) and check every I/O and allocation result.
- Keep memory management leak-free — verify changes under AddressSanitizer and UndefinedBehaviorSanitizer.

## Running Tests Locally

```bash
# Build and run with AddressSanitizer + UBSan
make asan && make test

# Build optimized release binary and run tests
make clean && make && make test
```

## Pull Request Checklist

1. Add or update test cases in `tests/run_tests.py` for any new feature or bug fix.
2. Verify `make asan && make test` passes with zero warnings or sanitizer findings.
3. Update `README.md` if CLI flags or user-facing behavior changed.
4. Keep commits focused with clear, descriptive messages.
