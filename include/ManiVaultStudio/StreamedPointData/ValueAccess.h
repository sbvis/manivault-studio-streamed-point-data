// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include <PointData/storage/interface/PointDataAccess.h>
#include <biovault_bfloat16/biovault_bfloat16.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <type_traits>

namespace mv::streamed_point_data
{
template <typename Value> inline float decodeValue(const PointDataAccessView& view, const char* bytes)
{
    if (!bytes || view.elementSizeBytes != sizeof(Value))
        throw std::runtime_error("Point-data access view has an inconsistent element size");

    Value value;
    std::memcpy(&value, bytes, sizeof(value));
    return static_cast<float>(value);
}

/** Returns one value from a row-major view after validating its shape and type. */
inline float valueAt(const PointDataAccessView& view, const std::uint64_t row, const std::uint64_t column)
{
    if (!view.data || row >= view.rows || column >= view.columns)
        throw std::out_of_range("Point-data access view coordinate is out of bounds");

    if (view.elementSizeBytes == 0)
        throw std::runtime_error("Point-data access view has a zero element size");

    const auto maxSize = static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max());
    if (view.columns > maxSize / view.elementSizeBytes)
        throw std::length_error("Point-data access view row exceeds addressable size");

    const auto rowBytes = view.columns * view.elementSizeBytes;
    if (view.rowStrideBytes < rowBytes)
        throw std::runtime_error("Point-data access view row stride is smaller than its row data");
    if (view.rowStrideBytes != 0 && row > maxSize / view.rowStrideBytes)
        throw std::length_error("Point-data access view row offset exceeds addressable size");

    if (column > maxSize / view.elementSizeBytes)
        throw std::length_error("Point-data access view column offset exceeds addressable size");

    const auto* bytes = view.rowData(row) + static_cast<std::size_t>(column * view.elementSizeBytes);

    switch (view.elementTypeIndex)
    {
    case 0:
        return decodeValue<float>(view, bytes);
    case 1:
        return decodeValue<biovault::bfloat16_t>(view, bytes);
    case 2:
        return decodeValue<std::int32_t>(view, bytes);
    case 3:
        return decodeValue<std::uint32_t>(view, bytes);
    case 4:
        return decodeValue<std::int16_t>(view, bytes);
    case 5:
        return decodeValue<std::uint16_t>(view, bytes);
    case 6:
        return decodeValue<std::int8_t>(view, bytes);
    case 7:
        return decodeValue<std::uint8_t>(view, bytes);
    default:
        throw std::invalid_argument("Unsupported point-data element type");
    }
}

/** Returns the first column value from a one-column view. */
inline float readValue(const PointDataAccessView& view, const std::uint64_t row)
{
    return valueAt(view, row, 0);
}

/** Returns the PointData element-type index for a supported C++ scalar type. */
template <typename ValueType> constexpr std::uint32_t elementTypeIndex()
{
    if constexpr (std::is_same_v<ValueType, float>)
        return 0;
    else if constexpr (std::is_same_v<ValueType, biovault::bfloat16_t>)
        return 1;
    else if constexpr (std::is_same_v<ValueType, std::int32_t>)
        return 2;
    else if constexpr (std::is_same_v<ValueType, std::uint32_t>)
        return 3;
    else if constexpr (std::is_same_v<ValueType, std::int16_t>)
        return 4;
    else if constexpr (std::is_same_v<ValueType, std::uint16_t>)
        return 5;
    else if constexpr (std::is_same_v<ValueType, std::int8_t>)
        return 6;
    else if constexpr (std::is_same_v<ValueType, std::uint8_t>)
        return 7;
    else
        return std::numeric_limits<std::uint32_t>::max();
}
} // namespace mv::streamed_point_data
