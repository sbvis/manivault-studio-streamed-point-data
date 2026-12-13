// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include <ManiVaultStudio/StreamedPointData/ValueAccess.h>

#include <PointData/PointData.h>

#include <algorithm>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace mv::streamed_point_data
{
namespace detail
{
struct NoProgress
{
    void operator()(float) const
    {
    }
};

template <typename Progress> void reportProgress(Progress& progress, const float fraction)
{
    if constexpr (std::is_invocable_v<Progress&, float>)
        progress(fraction);
}

template <typename Progress> struct ColumnProgress
{
    Progress& progress;
    std::uint64_t column;
    std::uint64_t columnCount;

    void operator()(const float fraction) const
    {
        const auto completedColumns = static_cast<float>(column + fraction);
        reportProgress(progress, completedColumns / static_cast<float>(columnCount));
    }
};

template <typename PointDataset> void validateDataset(const PointDataset& points)
{
    if (!points.isValid())
        throw std::invalid_argument("Cannot read an invalid point dataset");
}

template <typename Index> std::uint64_t checkedIndex(const Index index, const std::uint64_t limit, const char* message)
{
    using IndexType = std::remove_cvref_t<Index>;
    static_assert(std::is_integral_v<IndexType>, "Point-data indices must be integral");

    if constexpr (std::is_signed_v<IndexType>)
    {
        if (index < 0)
            throw std::out_of_range(message);
    }

    const auto value = static_cast<std::uint64_t>(index);
    if (value >= limit)
        throw std::out_of_range(message);

    return value;
}

template <typename PointDataset> void validateRows(const PointDataset& points, const std::vector<std::uint64_t>& rowIds)
{
    for (const auto row : rowIds)
    {
        if (row >= points->getNumPoints())
            throw std::out_of_range("Requested point-data row is out of range");
    }
}
template <typename PointDataset, typename Dimensions>
std::vector<std::uint64_t> checkedDimensions(const PointDataset& points, const Dimensions& dimensions)
{
    std::vector<std::uint64_t> selected;
    selected.reserve(dimensions.size());
    for (const auto dimension : dimensions)
        selected.push_back(
            checkedIndex(dimension, points->getNumDimensions(), "Requested point-data dimension is out of range"));
    return selected;
}
inline std::size_t checkedElementCount(const std::uint64_t rows, const std::uint64_t columns)
{
    const auto maxSize = static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max());
    if (rows != 0 && columns > maxSize / rows)
        throw std::length_error("Requested point-data result exceeds addressable size");

    return static_cast<std::size_t>(rows * columns);
}

template <typename Output, typename Visit, typename Progress>
void copyMatrixViews(const std::uint64_t rows, const std::uint64_t columns, Output& output, Visit&& visit,
                     Progress& progress)
{
    const auto valueCount = checkedElementCount(rows, columns);
    output.resize(valueCount);

    if (rows == 0 || columns == 0)
    {
        reportProgress(progress, 1.0f);
        return;
    }

    std::uint64_t outputRow = 0;
    std::uint64_t outputColumn = 0;
    std::uint64_t batchRows = 0;

    const auto consumeView = [&](const PointDataAccessView& view)
    {
        if (!view.data || view.rows == 0 || view.columns == 0 || view.columns > columns - outputColumn)
            throw std::runtime_error("Point-data visitor returned an invalid view shape");

        if (outputColumn == 0)
            batchRows = view.rows;
        else if (view.rows != batchRows)
            throw std::runtime_error("Point-data visitor changed row count within a column batch");

        if (outputRow > rows || view.rows > rows - outputRow)
            throw std::runtime_error("Point-data visitor returned too many rows");

        for (std::uint64_t row = 0; row < view.rows; ++row)
        {
            for (std::uint64_t column = 0; column < view.columns; ++column)
                output[static_cast<std::size_t>((outputRow + row) * columns + outputColumn + column)] =
                    valueAt(view, row, column);
        }

        outputColumn += view.columns;
        if (outputColumn == columns)
        {
            outputColumn = 0;
            outputRow += batchRows;
            batchRows = 0;
            reportProgress(progress, static_cast<float>(outputRow) / static_cast<float>(rows));
        }
    };

    visit(consumeView);

    if (outputRow != rows || outputColumn != 0)
        throw std::runtime_error("Point-data visitor returned an incomplete matrix");
}

template <typename Visit, typename Store, typename Progress>
void copyColumnViews(const std::uint64_t rows, Visit&& visit, Store&& store, Progress& progress)
{
    if (rows == 0)
    {
        reportProgress(progress, 1.0f);
        return;
    }

    std::uint64_t outputRow = 0;
    const auto consumeView = [&](const PointDataAccessView& view)
    {
        if (!view.data || view.columns != 1 || view.rows == 0 || outputRow > rows || view.rows > rows - outputRow)
            throw std::runtime_error("Point-data column visitor returned an invalid view shape");

        for (std::uint64_t row = 0; row < view.rows; ++row)
            store(static_cast<std::size_t>(outputRow++), readValue(view, row));

        reportProgress(progress, static_cast<float>(outputRow) / static_cast<float>(rows));
    };

    visit(consumeView);

    if (outputRow != rows)
        throw std::runtime_error("Point-data column visitor returned an unexpected row count");
}
} // namespace detail

template <typename PointDataset, typename Output, typename Progress = detail::NoProgress>
void copyColumn(const PointDataset& points, Output& output, const std::uint64_t dimension, Progress progress = {})
{
    detail::validateDataset(points);
    const auto checkedDimension =
        detail::checkedIndex(dimension, points->getNumDimensions(), "Requested point-data dimension is out of range");
    const auto rowCount = points->getNumPoints();
    output.resize(detail::checkedElementCount(rowCount, 1));

    const auto visit = [&](const auto& visitor) { points->visitColumns(checkedDimension, 1, visitor); };
    const auto store = [&](const std::size_t row, const float value) { output[row] = value; };
    detail::copyColumnViews(rowCount, visit, store, progress);
}

template <typename PointDataset, typename Output, typename Progress = detail::NoProgress>
void copyColumnForRows(const PointDataset& points, Output& output, const std::uint64_t dimension,
                       const std::vector<std::uint64_t>& rowIds, Progress progress = {})
{
    detail::validateDataset(points);
    const auto checkedDimension =
        detail::checkedIndex(dimension, points->getNumDimensions(), "Requested point-data dimension is out of range");
    detail::validateRows(points, rowIds);
    const auto rowCount = static_cast<std::uint64_t>(rowIds.size());
    output.resize(detail::checkedElementCount(rowCount, 1));

    const auto visit = [&](const auto& visitor) { points->visitColumns(checkedDimension, 1, rowIds, visitor); };
    const auto store = [&](const std::size_t row, const float value) { output[row] = value; };
    detail::copyColumnViews(rowCount, visit, store, progress);
}

template <typename PointDataset, typename Output, typename Progress = detail::NoProgress>
void copyRows(const PointDataset& points, Output& output, const std::uint64_t firstRow, const std::uint64_t rowCount,
              Progress progress = {})
{
    detail::validateDataset(points);
    if (firstRow > points->getNumPoints() || rowCount > points->getNumPoints() - firstRow)
        throw std::out_of_range("Requested point-data row range is out of bounds");

    const auto columnCount = points->getNumDimensions();
    const auto visit = [&](const auto& visitor) { points->visitRows(firstRow, rowCount, visitor); };
    detail::copyMatrixViews(rowCount, columnCount, output, visit, progress);
}

template <typename PointDataset, typename Output, typename Progress = detail::NoProgress>
void copyRows(const PointDataset& points, Output& output, const std::vector<std::uint64_t>& rowIds,
              Progress progress = {})
{
    detail::validateDataset(points);
    detail::validateRows(points, rowIds);
    const auto columnCount = points->getNumDimensions();
    const auto rowCount = static_cast<std::uint64_t>(rowIds.size());
    const auto visit = [&](const auto& visitor) { points->visitRows(rowIds, visitor); };
    detail::copyMatrixViews(rowCount, columnCount, output, visit, progress);
}

/**
 * Copies a contiguous row range in bounded chunks and passes each row-major
 * chunk to the consumer as (firstLogicalRow, values). The values reference is
 * valid only for the duration of the callback. A chunk contains at most
 * maxValuesPerChunk values, except that one row wider than the budget is kept
 * intact and therefore exceeds it.
 */
template <typename PointDataset, typename ChunkConsumer, typename Progress = detail::NoProgress>
void copyRowsInChunks(const PointDataset& points, const std::uint64_t firstRow, const std::uint64_t rowCount,
                      const std::size_t maxValuesPerChunk, ChunkConsumer&& consumeChunk, Progress progress = {})
{
    detail::validateDataset(points);
    if (maxValuesPerChunk == 0)
        throw std::invalid_argument("Maximum copied values per chunk must be greater than zero");

    const auto totalRows = points->getNumPoints();
    const auto columnCount = points->getNumDimensions();
    if (firstRow > totalRows || rowCount > totalRows - firstRow)
        throw std::out_of_range("Requested point-data row range is out of bounds");

    if (rowCount == 0 || columnCount == 0)
    {
        detail::reportProgress(progress, 1.0f);
        return;
    }

    const auto maxRowsPerChunk =
        std::max<std::uint64_t>(1, static_cast<std::uint64_t>(maxValuesPerChunk) / columnCount);
    std::uint64_t copiedRows = 0;
    while (copiedRows < rowCount)
    {
        const auto chunkRows = std::min(maxRowsPerChunk, rowCount - copiedRows);
        std::vector<float> chunk;
        copyRows(points, chunk, firstRow + copiedRows, chunkRows);
        std::invoke(consumeChunk, firstRow + copiedRows, chunk);
        copiedRows += chunkRows;
        detail::reportProgress(progress, static_cast<float>(copiedRows) / static_cast<float>(rowCount));
    }
}

template <typename PointDataset, typename Output, typename Progress = detail::NoProgress>
void copyRow(const PointDataset& points, Output& output, const std::uint64_t row, Progress progress = {})
{
    copyRows(points, output, row, 1, progress);
}

template <typename PointDataset, typename Output, typename Progress = detail::NoProgress>
void copyRange(const PointDataset& points, Output& output, const std::uint64_t firstRow, const std::uint64_t rowCount,
               const std::uint64_t firstColumn, const std::uint64_t columnCount, Progress progress = {})
{
    detail::validateDataset(points);
    if (firstRow > points->getNumPoints() || rowCount > points->getNumPoints() - firstRow ||
        firstColumn > points->getNumDimensions() || columnCount > points->getNumDimensions() - firstColumn)
        throw std::out_of_range("Requested point-data range is out of bounds");

    const auto visit = [&](const auto& visitor)
    { points->visitRange(firstRow, rowCount, firstColumn, columnCount, visitor); };
    detail::copyMatrixViews(rowCount, columnCount, output, visit, progress);
}

template <typename PointDataset, typename Output, typename Dimensions, typename Progress = detail::NoProgress>
void copyRangeForDimensions(const PointDataset& points, Output& output, const std::uint64_t firstRow,
                            const std::uint64_t rowCount, const Dimensions& dimensions, Progress progress = {})
{
    detail::validateDataset(points);
    if (firstRow > points->getNumPoints() || rowCount > points->getNumPoints() - firstRow)
        throw std::out_of_range("Requested point-data row range is out of bounds");

    const auto selectedDimensions = detail::checkedDimensions(points, dimensions);
    const auto columnCount = static_cast<std::uint64_t>(selectedDimensions.size());
    const auto valueCount = detail::checkedElementCount(rowCount, columnCount);
    output.resize(valueCount);

    if (rowCount == 0 || columnCount == 0)
    {
        detail::reportProgress(progress, 1.0f);
        return;
    }

    bool contiguousDimensions = true;
    for (std::size_t index = 1; index < selectedDimensions.size(); ++index)
    {
        if (selectedDimensions[index] != selectedDimensions[index - 1] + 1)
        {
            contiguousDimensions = false;
            break;
        }
    }
    if (contiguousDimensions)
    {
        const auto visit = [&](const auto& visitor)
        { points->visitRange(firstRow, rowCount, selectedDimensions.front(), columnCount, visitor); };
        detail::copyMatrixViews(rowCount, columnCount, output, visit, progress);
        return;
    }

    for (std::uint64_t outputColumn = 0; outputColumn < columnCount; ++outputColumn)
    {
        const auto dimension = selectedDimensions[static_cast<std::size_t>(outputColumn)];
        detail::ColumnProgress<Progress> columnProgress{progress, outputColumn, columnCount};
        auto store = [&](const std::size_t row, const float value)
        { output[row * static_cast<std::size_t>(columnCount) + static_cast<std::size_t>(outputColumn)] = value; };
        const auto visit = [&](const auto& visitor) { points->visitRange(firstRow, rowCount, dimension, 1, visitor); };
        detail::copyColumnViews(rowCount, visit, store, columnProgress);
    }
}

template <typename PointDataset, typename Output, typename Dimensions, typename Progress = detail::NoProgress>
void copyDataForDimensions(const PointDataset& points, Output& output, const Dimensions& dimensions,
                           Progress progress = {})
{
    detail::validateDataset(points);
    const auto selectedDimensions = detail::checkedDimensions(points, dimensions);

    const auto rowCount = points->getNumPoints();
    const auto columnCount = static_cast<std::uint64_t>(selectedDimensions.size());
    const auto visit = [&](const auto& visitor) { points->visitColumns(selectedDimensions, visitor); };
    detail::copyMatrixViews(rowCount, columnCount, output, visit, progress);
}

template <typename PointDataset, typename Output, typename Dimensions, typename Progress = detail::NoProgress>
void copyDataForDimensions(const PointDataset& points, Output& output, const Dimensions& dimensions,
                           const std::vector<std::uint64_t>& rowIds, Progress progress = {})
{
    detail::validateDataset(points);
    const auto selectedDimensions = detail::checkedDimensions(points, dimensions);
    detail::validateRows(points, rowIds);

    const auto rowCount = static_cast<std::uint64_t>(rowIds.size());
    const auto columnCount = static_cast<std::uint64_t>(selectedDimensions.size());
    output.resize(detail::checkedElementCount(rowCount, columnCount));

    if (rowCount == 0 || columnCount == 0)
    {
        detail::reportProgress(progress, 1.0f);
        return;
    }

    for (std::uint64_t outputColumn = 0; outputColumn < columnCount; ++outputColumn)
    {
        const auto dimension = selectedDimensions[static_cast<std::size_t>(outputColumn)];
        detail::ColumnProgress<Progress> columnProgress{progress, outputColumn, columnCount};
        auto store = [&](const std::size_t row, const float value)
        { output[row * static_cast<std::size_t>(columnCount) + static_cast<std::size_t>(outputColumn)] = value; };
        const auto visit = [&](const auto& visitor) { points->visitColumns(dimension, 1, rowIds, visitor); };
        detail::copyColumnViews(rowCount, visit, store, columnProgress);
    }
}
} // namespace mv::streamed_point_data
