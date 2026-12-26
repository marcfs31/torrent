#include "engine/text.h"

#include <catch2/catch_test_macros.hpp>

using torrent::format_bytes;
using torrent::printable;

TEST_CASE("keeps ordinary names") {
    CHECK(printable("ubuntu-24.04.iso") == "ubuntu-24.04.iso");
    CHECK(printable("naïve 日本語 🎵") == "naïve 日本語 🎵");
}

TEST_CASE("removes characters that could trick a terminal or a reader") {
    CHECK(printable("a\x1b[2Jb") == "a?[2Jb");
    CHECK(printable("a\r\nb") == "a??b");
    CHECK(printable("a\xC2\x9B"
                    "b") == "a?b"); // 8-bit control character
    CHECK(printable("song\xE2\x80\xAE"
                    "3pm.exe") == "song?3pm.exe"); // right-to-left override
}

TEST_CASE("replaces bytes that are not valid UTF-8") {
    CHECK(printable("a\xFF"
                    "b") == "a?b");
    CHECK(printable("a\xE2\x82") == "a??");    // cut short
    CHECK(printable("\xC0\x80") == "??");      // overlong
    CHECK(printable("\xED\xA0\x80") == "???"); // surrogate
}

TEST_CASE("formats sizes") {
    CHECK(format_bytes(0) == "0 B");
    CHECK(format_bytes(1023) == "1023 B");
    CHECK(format_bytes(1536) == "1.5 KiB");
    CHECK(format_bytes(5LL * 1024 * 1024 * 1024) == "5.0 GiB");
}
