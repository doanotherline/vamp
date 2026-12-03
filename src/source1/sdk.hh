#pragma once
#include <core/types.hh>

namespace source1 {
#pragma region send prop types

    enum class prop_type : std::int32_t {
        int32 = 0,
        float32 = 1,
        vector = 2,
        vector_xy = 3,
        string = 4,
        array = 5,
        data_table = 6,
        int64 = 7
    };

    inline constexpr std::int32_t prop_unsigned = 1 << 0;

#pragma endregion

#pragma region netvar tables

    struct RecvTable;

    struct RecvProp {
        const char* m_pVarName;
        prop_type m_RecvType;
        std::int32_t m_Flags;
        std::int32_t m_StringBufferSize;
        bool m_bInsideArray;
        const void* m_pExtraData;
        RecvProp* m_pArrayProp;
        void* m_ArrayLengthProxy;
        void* m_ProxyFn;
        void* m_DataTableProxyFn;
        RecvTable* m_pDataTable;
        std::int32_t m_Offset;
        std::int32_t m_ElementStride;
        std::int32_t m_nElements;
        const char* m_pParentArrayPropName;
    };

    struct RecvTable {
        RecvProp* m_pProps;
        std::int32_t m_nProps;
        void* m_pDecoder;
        const char* m_pNetTableName;
        bool m_bInitialized;
        bool m_bInMainList;
    };

    struct ClientClass {
        void* m_pCreateFn;
        void* m_pCreateEventFn;
        const char* m_pNetworkName;
        RecvTable* m_pRecvTable;
        ClientClass* m_pNext;
        std::int32_t m_ClassID;
    };

    struct CRecvPropExtra_UtlVector {
        void* m_DataTableProxyFn;
        void* m_ProxyFn;
        void* m_ResizeFn;
        void* m_EnsureCapacityFn;
        std::int32_t m_ElementStride;
        std::int32_t m_Offset;
        std::int32_t m_nMaxElements;
    };

#if defined(_WIN64)
    static_assert(offsetof(CRecvPropExtra_UtlVector, m_ProxyFn) == 0x8);
    static_assert(offsetof(CRecvPropExtra_UtlVector, m_ElementStride) == 0x20);
    static_assert(offsetof(CRecvPropExtra_UtlVector, m_Offset) == 0x24);
#else
    static_assert(offsetof(CRecvPropExtra_UtlVector, m_ProxyFn) == 0x4);
    static_assert(offsetof(CRecvPropExtra_UtlVector, m_ElementStride) == 0x10);
    static_assert(offsetof(CRecvPropExtra_UtlVector, m_Offset) == 0x14);
#endif

#if defined(_WIN64)
    static_assert(offsetof(RecvProp, m_pExtraData) == 0x18);
    static_assert(offsetof(RecvProp, m_RecvType) == 0x8);
    static_assert(offsetof(RecvProp, m_bInsideArray) == 0x14);
    static_assert(offsetof(RecvProp, m_ProxyFn) == 0x30);
    static_assert(offsetof(RecvProp, m_pDataTable) == 0x40);
    static_assert(offsetof(RecvProp, m_Offset) == 0x48);
    static_assert(offsetof(RecvProp, m_nElements) == 0x50);
    static_assert(sizeof(RecvProp) == 0x60);
#else
    static_assert(offsetof(RecvProp, m_pExtraData) == 0x14);
    static_assert(offsetof(RecvProp, m_RecvType) == 0x4);
    static_assert(offsetof(RecvProp, m_bInsideArray) == 0x10);
    static_assert(offsetof(RecvProp, m_ProxyFn) == 0x20);
    static_assert(offsetof(RecvProp, m_pDataTable) == 0x28);
    static_assert(offsetof(RecvProp, m_Offset) == 0x2C);
    static_assert(offsetof(RecvProp, m_nElements) == 0x34);
    static_assert(sizeof(RecvProp) == 0x3C);
#endif

#pragma endregion
}
