#pragma once
#include "kys_state.h"
#include <cstring>
#include <type_traits>
namespace kysppc
{
template<class T> void copySnapshotField(T& destination, const T& source)
{
    if constexpr (std::is_array_v<T>)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        std::memcpy(destination, source, sizeof(destination));
    }
    else destination = source;
}
}
