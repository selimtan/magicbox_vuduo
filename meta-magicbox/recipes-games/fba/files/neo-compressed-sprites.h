#pragma once

#include <algorithm>
#include <array>
#include <lz4.h>
#ifdef MB_NEO_COMPRESSED_PREFILL
#include "neo-hot-pages.h"
#include "neo-hot-pages-kof2003.h"
#include "neo-hot-pages-samsh5sp.h"
#endif

#ifndef MB_NEO_COMPRESSED_BLOCK
#define MB_NEO_COMPRESSED_BLOCK 16384
#endif

namespace {

enum class SpriteProfile { Kof99, Kof2003, SamuraiSpecial };

class CompressedSprites {
    static constexpr size_t PageBytes = MB_NEO_COMPRESSED_BLOCK;
    static constexpr size_t StoreLimit = 40 * 1024 * 1024;
    static constexpr size_t CacheLines = (1024 * 1024) / PageBytes;
#ifdef MB_NEO_HOT_PROFILE
    mutable std::array<uint32_t,(64 * 1024 * 1024) / PageBytes> reads{};
    mutable std::array<uint32_t,(64 * 1024 * 1024) / PageBytes> misses{};
#endif
    struct Page {
        uint32_t offset, length;
    };
    struct CacheLine {
        alignas(4) uint8_t pixels[PageBytes];
        size_t index = size_t(-1);
    };

    std::unique_ptr<uint8_t[]> bytes;
    std::vector<Page> pages;
    uint8_t *base{};

public:
#ifdef MB_NEO_HOT_PROFILE
    ~CompressedSprites() {
        for (size_t i=0;i<reads.size();++i) {
            if (reads[i])
                fprintf(stderr,"NEO_HOT_PAGE %zu %u %u\n",i,reads[i],misses[i]);
        }
    }
#endif
    size_t prepare(uint8_t *mapping, size_t length, SpriteProfile profile) {
        if (!mapping || !length || length % PageBytes || base)
            return 0;
        std::vector<Page> index(length / PageBytes);
        std::unique_ptr<uint8_t[]> store(new(std::nothrow) uint8_t[StoreLimit]);
        if (!store)
            return 0;
        std::array<char,LZ4_COMPRESSBOUND(PageBytes)> encoded;
#ifdef MB_NEO_COMPRESSED_PREFILL
        const uint16_t *first = std::begin(neoHotPages), *last = std::end(neoHotPages);
        if (profile == SpriteProfile::Kof2003) {
            first = std::begin(neoKof2003HotPages);
            last = std::end(neoKof2003HotPages);
        } else if (profile == SpriteProfile::SamuraiSpecial) {
            first = std::begin(neoSamuraiSpecialHotPages);
            last = std::end(neoSamuraiSpecialHotPages);
        }
#endif
        size_t written = 0;
        for (size_t page = 0; page < index.size(); ++page) {
            const auto *source = mapping + page * PageBytes;
            bool keepRaw = false;
#ifdef MB_NEO_COMPRESSED_PREFILL
            keepRaw = std::binary_search(first, last, page);
#endif
            const int size = keepRaw ? 0 : LZ4_compress_default(reinterpret_cast<const char *>(source),encoded.data(),
                                                                PageBytes,encoded.size());
            const bool compressed = size > 0 && size < int(PageBytes);
            const size_t stored = compressed ? size : PageBytes;
            const size_t next = (written + stored + 3) & ~size_t(3);
            if (next > StoreLimit)
                return 0;
            const void *data = compressed ? static_cast<const void *>(encoded.data()) : source;
            std::memcpy(store.get()+written,data,stored);
            index[page] = {static_cast<uint32_t>(written),static_cast<uint32_t>(stored)};
            written = next;
        }
        bytes = std::move(store);
        pages = std::move(index);
        base = mapping;
        return written + pages.size() * sizeof(Page);
    }

    bool owns(const uint8_t *mapping) const {
        return base && base == mapping;
    }

    uint8_t *tile(uint8_t *mapping, size_t offset) const {
        if (!owns(mapping))
            return mapping + offset;
        const size_t page = offset / PageBytes;
        if (page >= pages.size())
            return mapping + offset;
#ifdef MB_NEO_HOT_PROFILE
        if (page < reads.size())
            ++reads[page];
#endif
        const auto &record = pages[page];
        const size_t inner = offset % PageBytes;
        auto *stored = bytes.get()+record.offset;
        if (record.length == PageBytes)
            return stored+inner;
#if MB_NEO_COMPRESSED_BLOCK == 4096
        struct CacheSet {
            CacheLine line[2];
            unsigned next{};
        };
        thread_local std::unique_ptr<CacheSet[]> cache(new(std::nothrow) CacheSet[CacheLines / 2]);
        if (!cache)
            return mapping + offset;
        auto &set = cache[(page ^ (page >> 7)) % (CacheLines / 2)];
        const unsigned index = set.line[0].index==page ? 0 : set.line[1].index==page ? 1 : set.next;
        auto &line = set.line[index];
        set.next = 1 - index;
#else
        thread_local std::unique_ptr<CacheLine[]> cache(new(std::nothrow) CacheLine[CacheLines]);
        if (!cache)
            return mapping + offset;
        auto &line = cache[(page ^ (page >> 6)) % CacheLines];
#endif
        if (line.index != page) {
#ifdef MB_NEO_HOT_PROFILE
            if (page < misses.size())
                ++misses[page];
#endif
            line.index = size_t(-1);
            const int decoded = LZ4_decompress_safe(reinterpret_cast<const char *>(stored),
                reinterpret_cast<char *>(line.pixels),record.length,PageBytes);
            if (decoded != int(PageBytes))
                return mapping + offset;
            line.index = page;
        }
        return line.pixels+inner;
    }
};

CompressedSprites compressedSprites;

}

extern "C" bool magicboxNeoCompressedMap(const uint8_t *mapping) {
    return compressedSprites.owns(mapping);
}

extern "C" uint8_t *magicboxNeoCompressedTile(uint8_t *mapping, size_t offset) {
    return compressedSprites.tile(mapping,offset);
}
