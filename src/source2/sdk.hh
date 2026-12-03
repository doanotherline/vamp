#pragma once
#include <core/types.hh>
#include <model/model.hh>

namespace source2 {
#pragma region forward

    struct CSchemaType;
    struct CSchemaClassInfo;
    struct CSchemaEnumInfo;
    struct CSchemaSystemTypeScope;

#pragma endregion

#pragma region metadata

    struct CSchemaMetadataEntryData {
        const char* m_pszName;
        void* m_pData;
    };
    static_assert(sizeof(CSchemaMetadataEntryData) == 0x10);

#pragma endregion

#pragma region class binding

    struct CSchemaClassFieldData {
        const char* m_pszName;
        CSchemaType* m_pType;
        std::int32_t m_nSingleInheritanceOffset;
        std::uint16_t m_nStaticMetadataCount;
        std::uint16_t m_unPad16;
        CSchemaMetadataEntryData* m_pStaticMetadata;
    };
    static_assert(sizeof(CSchemaClassFieldData) == 0x20);

    struct CSchemaStaticFieldData {
        const char* m_pszName;
        CSchemaType* m_pType;
        void* m_pInstance;
        std::uint64_t m_unTail18;
    };
    static_assert(sizeof(CSchemaStaticFieldData) == 0x20);

    struct CSchemaBaseClassInfoData {
        std::uint32_t m_nOffset;
        std::uint32_t m_unPad04;
        CSchemaClassInfo* m_pClass;
    };
    static_assert(sizeof(CSchemaBaseClassInfoData) == 0x10);

    enum class class_flag : std::uint32_t {
        polymorphic = 1 << 0,
        abstract = 1 << 1,
        trivial_constructor = 1 << 2,
        trivial_destructor = 1 << 3
    };

    struct CSchemaClassInfo {
        void* m_pSelf;
        const char* m_pszName;
        void* m_pUnk10;
        void* m_pUnk18;
        std::uint32_t m_nSize;
        std::uint16_t m_nFieldCount;
        std::uint16_t m_nStaticMetadataCount;
        std::uint8_t m_nAlignment;
        std::uint8_t m_nBaseClassCount;
        std::uint16_t m_unPad22;
        std::uint32_t m_unPad24;
        CSchemaClassFieldData* m_pFields;
        CSchemaBaseClassInfoData* m_pBaseClasses;
        void* m_pUnk38;
        CSchemaMetadataEntryData* m_pStaticMetadata;
        void* m_pUnk48;
        void* m_pUnk50;
        std::uint32_t m_nFlags;
        std::uint32_t m_unPad5c;
        void* m_pUnk60;
    };
    static_assert(offsetof(CSchemaClassInfo, m_nSize) == 0x20);
    static_assert(offsetof(CSchemaClassInfo, m_nAlignment) == 0x28);
    static_assert(offsetof(CSchemaClassInfo, m_pFields) == 0x30);
    static_assert(offsetof(CSchemaClassInfo, m_pBaseClasses) == 0x38);
    static_assert(offsetof(CSchemaClassInfo, m_pStaticMetadata) == 0x48);
    static_assert(offsetof(CSchemaClassInfo, m_nFlags) == 0x60);
    static_assert(sizeof(CSchemaClassInfo) == 0x70);

#pragma endregion

#pragma region enum binding

    struct CSchemaEnumeratorInfoData {
        const char* m_pszName;
        std::uint64_t m_nValue;
        std::uint16_t m_nStaticMetadataCount;
        std::uint16_t m_unPad12;
        std::uint32_t m_unPad14;
        CSchemaMetadataEntryData* m_pStaticMetadata;
    };
    static_assert(sizeof(CSchemaEnumeratorInfoData) == 0x20);

    struct CSchemaEnumInfo {
        void* m_pSelf;
        const char* m_pszName;
        void* m_pUnk10;
        std::uint8_t m_nAlignment;
        std::uint8_t m_unPad19;
        std::uint16_t m_unPad1a;
        std::uint16_t m_nEnumeratorCount;
        std::uint16_t m_nStaticMetadataCount;
        CSchemaEnumeratorInfoData* m_pEnumerators;
        CSchemaMetadataEntryData* m_pStaticMetadata;
        std::uint64_t m_unPad30;
        std::uint64_t m_nSmallestValue;
        std::uint64_t m_nLargestValue;
    };
    static_assert(offsetof(CSchemaEnumInfo, m_nEnumeratorCount) == 0x1c);
    static_assert(offsetof(CSchemaEnumInfo, m_pEnumerators) == 0x20);
    static_assert(offsetof(CSchemaEnumInfo, m_pStaticMetadata) == 0x28);
    static_assert(offsetof(CSchemaEnumInfo, m_nSmallestValue) == 0x38);
    static_assert(sizeof(CSchemaEnumInfo) == 0x48);

#pragma endregion

#pragma region type

    struct CSchemaType {
        void* m_pVTable;
        const char* m_pszName;
        CSchemaSystemTypeScope* m_pTypeScope;
        std::uint8_t m_unTypeCategory;
        std::uint8_t m_unAtomicCategory;
        std::uint16_t m_unPad1a;
        std::uint32_t m_unPad1c;

        [[nodiscard]] model::type_category category() const noexcept { return static_cast<model::type_category>(m_unTypeCategory); }
        [[nodiscard]] model::atomic_category atomic() const noexcept { return static_cast<model::atomic_category>(m_unAtomicCategory); }
    };
    static_assert(sizeof(CSchemaType) == 0x20);

    inline constexpr std::ptrdiff_t type_payload = 0x20;
    inline constexpr std::ptrdiff_t type_array_element_size = 0x24;
    inline constexpr std::ptrdiff_t type_array_element_type = 0x28;
    inline constexpr std::ptrdiff_t type_template_first = 0x30;
    inline constexpr std::ptrdiff_t type_template_second = 0x38;

#pragma endregion

#pragma region hash table

    struct tshash_entry {
        std::uint64_t m_uiKey;
        tshash_entry* m_pNext;
        void* m_pData;
    };
    static_assert(sizeof(tshash_entry) == 0x18);

    struct tshash_bucket {
        void* m_AddLock;
        tshash_entry* m_pFirst;
        tshash_entry* m_pFirstUncommitted;
    };
    static_assert(sizeof(tshash_bucket) == 0x18);

    inline constexpr std::size_t tshash_bucket_count = 256;

    struct CUtlTSHash {
        std::uint8_t m_EntryMemory[0x60];
        tshash_bucket m_aBuckets[tshash_bucket_count];
        bool m_bNeedsCommit;
        std::uint8_t m_unPad1861[0xf];
    };
    static_assert(offsetof(CUtlTSHash, m_aBuckets) == 0x60);
    static_assert(sizeof(CUtlTSHash) == 0x1870);

#pragma endregion

#pragma region vector

    template <class T> struct CUtlVectorLite {
        std::uint32_t m_Size;
        std::uint32_t m_unPad04;
        T* m_pElements;
    };
    static_assert(sizeof(CUtlVectorLite<void*>) == 0x10);

#pragma endregion

#pragma region scope

    inline constexpr std::ptrdiff_t scope_name = 0x08;
    inline constexpr std::size_t scope_name_capacity = 256;
    inline constexpr std::ptrdiff_t scope_global = 0x108;
    inline constexpr std::size_t scope_extent = 0x200;

#pragma endregion

#pragma region hashing

    [[nodiscard]] inline std::uint32_t murmur2(const char* text, std::uint32_t seed = 0xBAADFEEDu) {
        if (!text) return seed;
        constexpr std::uint32_t m = 0x5bd1e995u;
        std::uint32_t length = 0;
        while (text[length]) ++length;
        std::uint32_t hash = seed ^ length;
        const std::uint8_t* cursor = reinterpret_cast<const std::uint8_t*>(text);
        std::uint32_t remaining = length;
        while (remaining >= 4) {
            std::uint32_t block = static_cast<std::uint32_t>(cursor[0]) | (static_cast<std::uint32_t>(cursor[1]) << 8) | (static_cast<std::uint32_t>(cursor[2]) << 16) | (static_cast<std::uint32_t>(cursor[3]) << 24);
            block *= m;
            block ^= block >> 24;
            block *= m;
            hash *= m;
            hash ^= block;
            cursor += 4;
            remaining -= 4;
        }
        if (remaining == 3) hash ^= static_cast<std::uint32_t>(cursor[2]) << 16;
        if (remaining >= 2) hash ^= static_cast<std::uint32_t>(cursor[1]) << 8;
        if (remaining >= 1) { hash ^= cursor[0]; hash *= m; }
        hash ^= hash >> 13;
        hash *= m;
        hash ^= hash >> 15;
        return hash;
    }

#pragma endregion
}
