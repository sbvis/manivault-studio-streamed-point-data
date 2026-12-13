// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include <ManiVaultStudio/StreamedPointData/ValueAccess.h>

#include <PointData/PointData.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

namespace mv::streamed_point_data
{
enum class NaNPolicy
{
    Propagate,
    Ignore
};

/**
 * Streaming summary for a sequence of point-data values.
 *
 * count excludes NaN values; nanCount reports them separately. An empty
 * sequence has no mean, extrema, or variance. Population and sample variance
 * are both provided so callers can choose the intended statistic.
 */
struct Statistics
{
    std::uint64_t count = 0;
    std::uint64_t nanCount = 0;
    std::uint64_t nonZeroCount = 0;
    double sum = 0.0;
    std::optional<double> mean;
    std::optional<double> minimum;
    std::optional<double> maximum;
    std::optional<double> populationVariance;
    std::optional<double> sampleVariance;
    std::optional<double> populationStandardDeviation;
    std::optional<double> sampleStandardDeviation;
};

class StatisticsAccumulator
{
public:
    void add(const double value)
    {
        if (std::isnan(value))
        {
            ++_nanCount;
            return;
        }

        ++_count;
        if (value != 0.0)
            ++_nonZeroCount;

        _sum += value;
        if (_count == 1)
        {
            _mean = value;
            _minimum = value;
            _maximum = value;
            return;
        }

        const auto delta = value - _mean;
        _mean += delta / static_cast<long double>(_count);
        _sumSquaredDifferences += delta * (value - _mean);
        _minimum = std::min(_minimum, static_cast<long double>(value));
        _maximum = std::max(_maximum, static_cast<long double>(value));
    }

    void merge(const StatisticsAccumulator& other)
    {
        _nanCount += other._nanCount;
        _nonZeroCount += other._nonZeroCount;

        if (other._count == 0)
            return;
        if (_count == 0)
        {
            _count = other._count;
            _sum = other._sum;
            _mean = other._mean;
            _sumSquaredDifferences = other._sumSquaredDifferences;
            _minimum = other._minimum;
            _maximum = other._maximum;
            return;
        }

        const auto combinedCount = _count + other._count;
        const auto delta = other._mean - _mean;
        _sumSquaredDifferences += other._sumSquaredDifferences + delta * delta * static_cast<long double>(_count) *
                                                                     static_cast<long double>(other._count) /
                                                                     static_cast<long double>(combinedCount);
        _mean += delta * static_cast<long double>(other._count) / static_cast<long double>(combinedCount);
        _sum += other._sum;
        _count = combinedCount;
        _minimum = std::min(_minimum, other._minimum);
        _maximum = std::max(_maximum, other._maximum);
    }

    Statistics result(const NaNPolicy nanPolicy = NaNPolicy::Propagate) const
    {
        Statistics statistics;
        statistics.count = _count;
        statistics.nanCount = _nanCount;
        statistics.nonZeroCount = _nonZeroCount;

        const auto propagateNaN = nanPolicy == NaNPolicy::Propagate && _nanCount != 0;
        if (propagateNaN)
        {
            const auto nan = std::numeric_limits<double>::quiet_NaN();
            statistics.sum = nan;
            statistics.mean = nan;
            statistics.minimum = nan;
            statistics.maximum = nan;
            statistics.populationVariance = nan;
            statistics.populationStandardDeviation = nan;
            if (_count > 1)
            {
                statistics.sampleVariance = nan;
                statistics.sampleStandardDeviation = nan;
            }
            return statistics;
        }

        statistics.sum = static_cast<double>(_sum);
        if (_count == 0)
            return statistics;

        const auto mean = static_cast<double>(_mean);
        const auto minimum = static_cast<double>(_minimum);
        const auto maximum = static_cast<double>(_maximum);
        const auto populationVariance = static_cast<double>(_sumSquaredDifferences / static_cast<long double>(_count));

        statistics.mean = mean;
        statistics.minimum = minimum;
        statistics.maximum = maximum;
        statistics.populationVariance = populationVariance;
        statistics.populationStandardDeviation = std::sqrt(populationVariance);

        if (_count > 1)
        {
            const auto sampleVariance =
                static_cast<double>(_sumSquaredDifferences / static_cast<long double>(_count - 1));
            statistics.sampleVariance = sampleVariance;
            statistics.sampleStandardDeviation = std::sqrt(sampleVariance);
        }

        return statistics;
    }

private:
    std::uint64_t _count = 0;
    std::uint64_t _nanCount = 0;
    std::uint64_t _nonZeroCount = 0;
    long double _sum = 0.0L;
    long double _mean = 0.0L;
    long double _sumSquaredDifferences = 0.0L;
    long double _minimum = 0.0L;
    long double _maximum = 0.0L;
};

template <typename PointDataset>
Statistics columnStatistics(const PointDataset& points, const std::uint64_t dimension,
                            const NaNPolicy nanPolicy = NaNPolicy::Propagate)
{
    if (!points.isValid())
        throw std::invalid_argument("Cannot read an invalid point dataset");
    if (dimension >= points->getNumDimensions())
        throw std::out_of_range("Requested point-data dimension is out of range");

    StatisticsAccumulator accumulator;
    points->visitColumns(dimension, 1,
                         [&](const PointDataAccessView& view)
                         {
                             if (view.columns != 1)
                                 throw std::runtime_error("Point-data column visitor returned an invalid view shape");
                             for (std::uint64_t row = 0; row < view.rows; ++row)
                                 accumulator.add(readValue(view, row));
                         });
    return accumulator.result(nanPolicy);
}

template <typename PointDataset>
Statistics columnStatistics(const PointDataset& points, const std::uint64_t dimension,
                            const std::vector<std::uint64_t>& rowIds, const NaNPolicy nanPolicy = NaNPolicy::Propagate)
{
    if (!points.isValid())
        throw std::invalid_argument("Cannot read an invalid point dataset");
    if (dimension >= points->getNumDimensions())
        throw std::out_of_range("Requested point-data dimension is out of range");

    StatisticsAccumulator accumulator;
    points->visitColumns(dimension, 1, rowIds,
                         [&](const PointDataAccessView& view)
                         {
                             if (view.columns != 1)
                                 throw std::runtime_error("Point-data column visitor returned an invalid view shape");
                             for (std::uint64_t row = 0; row < view.rows; ++row)
                                 accumulator.add(readValue(view, row));
                         });
    return accumulator.result(nanPolicy);
}

template <typename PointDataset>
Statistics rowStatistics(const PointDataset& points, const std::uint64_t row,
                         const NaNPolicy nanPolicy = NaNPolicy::Propagate)
{
    if (!points.isValid())
        throw std::invalid_argument("Cannot read an invalid point dataset");
    if (row >= points->getNumPoints())
        throw std::out_of_range("Requested point-data row is out of range");

    StatisticsAccumulator accumulator;
    points->visitRows(row, 1,
                      [&](const PointDataAccessView& view)
                      {
                          for (std::uint64_t rowIndex = 0; rowIndex < view.rows; ++rowIndex)
                              for (std::uint64_t column = 0; column < view.columns; ++column)
                                  accumulator.add(valueAt(view, rowIndex, column));
                      });
    return accumulator.result(nanPolicy);
}

template <typename PointDataset>
Statistics rangeStatistics(const PointDataset& points, const std::uint64_t firstRow, const std::uint64_t rowCount,
                           const std::uint64_t firstColumn, const std::uint64_t columnCount,
                           const NaNPolicy nanPolicy = NaNPolicy::Propagate)
{
    if (!points.isValid())
        throw std::invalid_argument("Cannot read an invalid point dataset");
    if (firstRow > points->getNumPoints() || rowCount > points->getNumPoints() - firstRow ||
        firstColumn > points->getNumDimensions() || columnCount > points->getNumDimensions() - firstColumn)
        throw std::out_of_range("Requested point-data range is out of bounds");

    StatisticsAccumulator accumulator;
    points->visitRange(firstRow, rowCount, firstColumn, columnCount,
                       [&](const PointDataAccessView& view)
                       {
                           for (std::uint64_t row = 0; row < view.rows; ++row)
                               for (std::uint64_t column = 0; column < view.columns; ++column)
                                   accumulator.add(valueAt(view, row, column));
                       });
    return accumulator.result(nanPolicy);
}

template <typename PointDataset>
std::optional<double> meanColumn(const PointDataset& points, const std::uint64_t dimension,
                                 const NaNPolicy nanPolicy = NaNPolicy::Propagate)
{
    return columnStatistics(points, dimension, nanPolicy).mean;
}

template <typename PointDataset>
std::optional<double> meanRow(const PointDataset& points, const std::uint64_t row,
                              const NaNPolicy nanPolicy = NaNPolicy::Propagate)
{
    return rowStatistics(points, row, nanPolicy).mean;
}
} // namespace mv::streamed_point_data
