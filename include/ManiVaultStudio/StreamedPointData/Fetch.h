// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include <PointData/PointData.h>

#include <cstdint>
#include <stdexcept>
#include <vector>

namespace mv::streamed_point_data
{
enum class FetchMode
{
    SingleRow,
    RowRange,
    RowList,
    SingleColumn,
    ColumnRange,
    ColumnList,
    ColumnsForRows,
    ColumnListForRows,
    Range2D
};

namespace detail
{
template <typename PointDataset> void validateFetchDataset(const PointDataset& points)
{
    if (!points.isValid())
        throw std::invalid_argument("Cannot read an invalid point dataset");
}

template <typename PointDataset>
void validateRowIds(const PointDataset& points, const std::vector<std::uint64_t>& rowIds)
{
    for (const auto row : rowIds)
    {
        if (row >= points->getNumPoints())
            throw std::out_of_range("Requested point-data row is out of range");
    }
}

template <typename PointDataset>
void validateColumnIds(const PointDataset& points, const std::vector<std::uint64_t>& columnIds)
{
    for (const auto column : columnIds)
    {
        if (column >= points->getNumDimensions())
            throw std::out_of_range("Requested point-data dimension is out of range");
    }
}
} // namespace detail

/**
 * Visits requested point data without materializing a complete result.
 *
 * Access views are intended to be consumed in the callback. Let exceptions
 * from the callback and the PointData visitor propagate to the caller.
 */
template <typename PointDataset, typename Visitor>
void fetchPointData(const PointDataset& points, const FetchMode mode, Visitor&& visitor, const std::uint64_t rowId = 0,
                    const std::uint64_t firstRow = 0, const std::uint64_t rowCount = 0,
                    const std::vector<std::uint64_t>& rowIds = {}, const std::uint64_t columnId = 0,
                    const std::uint64_t firstColumn = 0, const std::uint64_t columnCount = 0,
                    const std::vector<std::uint64_t>& columnIds = {})
{
    detail::validateFetchDataset(points);

    const auto rows = points->getNumPoints();
    const auto columns = points->getNumDimensions();

    switch (mode)
    {
    case FetchMode::SingleRow:
        if (rowId >= rows)
            throw std::out_of_range("Requested point-data row is out of range");
        points->visitRows(rowId, 1, visitor);
        break;

    case FetchMode::RowRange:
        if (firstRow > rows || rowCount > rows - firstRow)
            throw std::out_of_range("Requested point-data row range is out of bounds");
        points->visitRows(firstRow, rowCount, visitor);
        break;

    case FetchMode::RowList:
        detail::validateRowIds(points, rowIds);
        points->visitRows(rowIds, visitor);
        break;

    case FetchMode::SingleColumn:
        if (columnId >= columns)
            throw std::out_of_range("Requested point-data dimension is out of range");
        points->visitColumns(columnId, 1, visitor);
        break;

    case FetchMode::ColumnRange:
        if (firstColumn > columns || columnCount > columns - firstColumn)
            throw std::out_of_range("Requested point-data column range is out of bounds");
        points->visitColumns(firstColumn, columnCount, visitor);
        break;

    case FetchMode::ColumnList:
        detail::validateColumnIds(points, columnIds);
        points->visitColumns(columnIds, visitor);
        break;

    case FetchMode::ColumnsForRows:
        if (firstColumn > columns || columnCount > columns - firstColumn)
            throw std::out_of_range("Requested point-data column range is out of bounds");
        detail::validateRowIds(points, rowIds);
        points->visitColumns(firstColumn, columnCount, rowIds, visitor);
        break;

    case FetchMode::ColumnListForRows:
        detail::validateColumnIds(points, columnIds);
        detail::validateRowIds(points, rowIds);
        for (const auto column : columnIds)
            points->visitColumns(column, 1, rowIds, visitor);
        break;

    case FetchMode::Range2D:
        if (firstRow > rows || rowCount > rows - firstRow || firstColumn > columns ||
            columnCount > columns - firstColumn)
            throw std::out_of_range("Requested point-data range is out of bounds");
        points->visitRange(firstRow, rowCount, firstColumn, columnCount, visitor);
        break;

    default:
        throw std::invalid_argument("Unsupported point-data fetch mode");
    }
}
} // namespace mv::streamed_point_data
