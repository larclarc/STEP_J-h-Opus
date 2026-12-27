#pragma once

// Ogg Opus metadata-only rewriting (RFC 7845, sections 3 and 5.2).
// The caller writes to a temporary file and replaces the original only on success.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace ste_opus {

using Bytes = std::vector<unsigned char>;
struct Update { std::string key; std::string value; };
enum class Result { Error, Unchanged, Written };

// A bound on the metadata packet, not the size of the audio file.
constexpr size_t MaxTags = 120u * 1024u * 1024u;

inline uint32_t Read32(const unsigned char* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
        (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline void Put32(unsigned char* p, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<unsigned char>(value >> (8 * i));
}
inline void Append32(Bytes& b, uint32_t value) {
    unsigned char p[4];
    Put32(p, value);
    b.insert(b.end(), p, p + 4);
}

inline uint32_t PageCRC(const Bytes& b) {
    static const auto table = [] {
        std::array<uint32_t, 256> t{};
        for (unsigned i = 0; i < 256; ++i) {
            uint32_t v = uint32_t(i) << 24;
            for (unsigned j = 0; j < 8; ++j)
                v = (v << 1) ^ ((v & 0x80000000u) ? 0x04c11db7u : 0u);
            t[i] = v;
        }
        return t;
    }();
    uint32_t crc = 0;
    for (size_t i = 0; i < b.size(); ++i) {
        const unsigned char value = (i >= 22 && i < 26) ? 0 : b[i];
        crc = (crc << 8) ^ table[((crc >> 24) ^ value) & 255u];
    }
    return crc;
}

struct Page {
    Bytes bytes;
    unsigned flags() const { return bytes[5]; }
    unsigned segments() const { return bytes[26]; }
    size_t body() const { return 27u + segments(); }
    uint32_t serial() const { return Read32(bytes.data() + 14); }
    uint32_t sequence() const { return Read32(bytes.data() + 18); }
    bool endsPacket() const { return segments() && bytes[body() - 1] < 255; }
    bool granuleIs(unsigned char value) const {
        for (size_t i = 6; i < 14; ++i) if (bytes[i] != value) return false;
        return true;
    }
};

enum class ReadResult { Page, End, Error };
inline ReadResult ReadPage(FILE* input, Page& page) {
    page.bytes.resize(27);
    const size_t n = std::fread(page.bytes.data(), 1, 27, input);
    if (n == 0 && std::feof(input) && !std::ferror(input)) return ReadResult::End;
    if (n != 27 || std::memcmp(page.bytes.data(), "OggS", 4) ||
        page.bytes[4] != 0 || (page.flags() & ~7u)) return ReadResult::Error;
    const unsigned segments = page.segments();
    page.bytes.resize(27u + segments);
    if (std::fread(page.bytes.data() + 27, 1, segments, input) != segments)
        return ReadResult::Error;
    size_t bodySize = 0;
    for (unsigned i = 0; i < segments; ++i) bodySize += page.bytes[27 + i];
    const size_t headerSize = page.body();
    page.bytes.resize(headerSize + bodySize);
    if (std::fread(page.bytes.data() + headerSize, 1, bodySize, input) != bodySize ||
        Read32(page.bytes.data() + 22) != PageCRC(page.bytes)) return ReadResult::Error;
    return ReadResult::Page;
}
inline bool WritePage(FILE* output, const Page& page) {
    return std::fwrite(page.bytes.data(), 1, page.bytes.size(), output) == page.bytes.size();
}

inline bool IsSinglePacketPage(const Page& p) {
    if (!p.segments() || !p.endsPacket()) return false;
    for (unsigned i = 0; i + 1 < p.segments(); ++i)
        if (p.bytes[27 + i] != 255) return false;
    return true;
}
inline bool StartsWith(const unsigned char* p, size_t length, const char* magic, size_t n) {
    return length >= n && std::memcmp(p, magic, n) == 0;
}

inline bool Take32(const Bytes& input, size_t& pos, uint32_t& value) {
    if (pos > input.size() || input.size() - pos < 4) return false;
    value = Read32(input.data() + pos);
    pos += 4;
    return true;
}
inline bool TakeString(const Bytes& input, size_t& pos, std::string& s) {
    uint32_t length;
    if (!Take32(input, pos, length) || length > input.size() - pos) return false;
    s.assign(reinterpret_cast<const char*>(input.data() + pos), length);
    pos += length;
    return true;
}
inline unsigned char UpperAscii(unsigned char c) {
    return c >= 'a' && c <= 'z' ? static_cast<unsigned char>(c - 'a' + 'A') : c;
}
inline bool HasKey(const std::string& comment, const std::string& key) {
    if (comment.size() <= key.size() || comment[key.size()] != '=') return false;
    for (size_t i = 0; i < key.size(); ++i)
        if (UpperAscii(static_cast<unsigned char>(comment[i])) !=
            UpperAscii(static_cast<unsigned char>(key[i]))) return false;
    return true;
}

// Keep the vendor, untouched comment bytes (including duplicates), and trailing
// padding/application data. Replace only explicitly changed keys.
inline Result UpdateTags(const Bytes& old, const std::vector<Update>& changes, Bytes& result) {
    if (!StartsWith(old.data(), old.size(), "OpusTags", 8) || old.size() > MaxTags)
        return Result::Error;
    size_t pos = 8;
    std::string vendor;
    uint32_t count;
    if (!TakeString(old, pos, vendor) || !Take32(old, pos, count) ||
        count > (old.size() - pos) / 4 || count > 1000000u) return Result::Error;
    std::vector<std::string> comments;
    for (uint32_t i = 0; i < count; ++i) {
        std::string c;
        if (!TakeString(old, pos, c)) return Result::Error;
        comments.push_back(std::move(c));
    }
    bool changed = false;
    for (const auto& update : changes) {
        // The existing UI gives COMMENT precedence over DESCRIPTION.
        const bool alias = update.key == "COMMENT";
        bool found = false, foundPrimary = false;
        std::string previous;
        for (const auto& c : comments) {
            if (!found && alias && HasKey(c, "DESCRIPTION")) {
                found = true; previous = c.substr(12);
            }
            if (!foundPrimary && HasKey(c, update.key)) {
                found = foundPrimary = true; previous = c.substr(update.key.size() + 1);
            }
        }
        if (previous == update.value) continue;
        const std::string key = alias && found && !foundPrimary ? "DESCRIPTION" : update.key;
        std::vector<std::string> next;
        for (auto& c : comments) {
            if (!HasKey(c, update.key) && !(alias && HasKey(c, "DESCRIPTION")))
                next.push_back(std::move(c));
        }
        if (!update.value.empty()) next.push_back(key + "=" + update.value);
        comments.swap(next);
        changed = true;
    }
    if (!changed) return Result::Unchanged;
    result.assign(old.begin(), old.begin() + 8);
    Append32(result, static_cast<uint32_t>(vendor.size()));
    result.insert(result.end(), vendor.begin(), vendor.end());
    Append32(result, static_cast<uint32_t>(comments.size()));
    for (const auto& c : comments) {
        if (result.size() > MaxTags - 4 || c.size() > MaxTags - result.size() - 4)
            return Result::Error;
        Append32(result, static_cast<uint32_t>(c.size()));
        result.insert(result.end(), c.begin(), c.end());
    }
    if (result.size() > MaxTags || old.size() - pos > MaxTags - result.size()) return Result::Error;
    result.insert(result.end(), old.begin() + pos, old.end());
    return Result::Written;
}

inline bool WriteTagPages(FILE* output, const Bytes& packet, uint32_t serial, uint32_t& sequence) {
    size_t pos = 0;
    bool first = true;
    for (;;) {
        Bytes lacing;
        const size_t start = pos;
        bool completed = false;
        while (lacing.size() < 255) {
            const size_t remaining = packet.size() - pos;
            if (remaining < 255) {
                lacing.push_back(static_cast<unsigned char>(remaining));
                pos += remaining;
                completed = true;
                break;
            }
            lacing.push_back(255);
            pos += 255;
        }
        Page page;
        page.bytes.assign(27, 0);
        std::memcpy(page.bytes.data(), "OggS", 4);
        page.bytes[5] = first ? 0 : 1;
        if (!completed) for (size_t i = 6; i < 14; ++i) page.bytes[i] = 255;
        Put32(page.bytes.data() + 14, serial);
        Put32(page.bytes.data() + 18, sequence++);
        page.bytes[26] = static_cast<unsigned char>(lacing.size());
        page.bytes.insert(page.bytes.end(), lacing.begin(), lacing.end());
        page.bytes.insert(page.bytes.end(), packet.begin() + start, packet.begin() + pos);
        Put32(page.bytes.data() + 22, PageCRC(page.bytes));
        if (!WritePage(output, page)) return false;
        if (completed) return true;
        first = false;
    }
}

// Only a single, complete logical Ogg Opus stream is accepted for editing.
// The ID page is copied verbatim; audio pages keep their lacing, packet bytes,
// flags and granule positions. Only the sequence number and CRC may change.
inline Result Rewrite(FILE* input, FILE* output, const std::vector<Update>& changes) {
    Page id, page;
    if (ReadPage(input, id) != ReadResult::Page || id.flags() != 2 || id.sequence() != 0 ||
        !id.granuleIs(0) || !IsSinglePacketPage(id) ||
        !StartsWith(id.bytes.data() + id.body(), id.bytes.size() - id.body(), "OpusHead", 8) ||
        id.bytes.size() - id.body() < 19) return Result::Error;
    const uint32_t serial = id.serial();
    uint32_t oldSequence = 1, newSequence = 1;
    Bytes oldTags, newTags;
    bool first = true;
    for (;;) {
        if (ReadPage(input, page) != ReadResult::Page || page.serial() != serial ||
            page.sequence() != oldSequence++ || page.flags() != (first ? 0u : 1u) || !page.segments())
            return Result::Error;
        const bool complete = page.endsPacket();
        for (unsigned i = 0; i + 1 < page.segments(); ++i)
            if (page.bytes[27 + i] != 255) return Result::Error;
        if (!page.granuleIs(complete ? 0 : 255) || page.bytes.size() - page.body() > MaxTags - oldTags.size())
            return Result::Error;
        oldTags.insert(oldTags.end(), page.bytes.begin() + page.body(), page.bytes.end());
        if (complete) break;
        first = false;
    }
    const Result updated = UpdateTags(oldTags, changes, newTags);
    if (updated != Result::Written) return updated;
    if (!WritePage(output, id) || !WriteTagPages(output, newTags, serial, newSequence)) return Result::Error;
    bool ended = false, continued = false;
    for (;;) {
        const ReadResult r = ReadPage(input, page);
        if (r == ReadResult::End) break;
        if (r != ReadResult::Page || ended || page.serial() != serial || page.sequence() != oldSequence++ ||
            (page.flags() & 2u) || !!(page.flags() & 1u) != continued || !page.segments()) return Result::Error;
        continued = !page.endsPacket();
        ended = (page.flags() & 4u) != 0;
        if (ended && continued) return Result::Error;
        if (page.sequence() != newSequence) {
            Put32(page.bytes.data() + 18, newSequence);
            Put32(page.bytes.data() + 22, PageCRC(page.bytes));
        }
        ++newSequence;
        if (!WritePage(output, page)) return Result::Error;
    }
    return ended ? Result::Written : Result::Error;
}

} // namespace ste_opus
