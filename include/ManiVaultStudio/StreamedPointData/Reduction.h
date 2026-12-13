// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include <Eigen/Core>
#include <Eigen/Eigenvalues>
#include <Eigen/QR>
#include <Eigen/SVD>

#include <ManiVaultStudio/StreamedPointData/Copy.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <stdexcept>
#include <vector>

namespace mv::streamed_point_data
{
enum class PcaAlgorithm
{
    Svd,
    Covariance
};

enum class PcaNormalization
{
    None,
    Mean,
    MinMax
};

// loadBlock must fill a row-major block of rowCount x numDimensions values.
// Memory use is bounded by the configured component matrix, one input block,
// and the requested output matrix; the full input matrix is never retained.
inline bool pcaStream(const std::function<void(std::size_t, std::size_t, float*)>& loadBlock, const std::size_t numRows,
                      const std::size_t numDimensions, std::vector<float>& output, std::size_t& numComponents,
                      const PcaAlgorithm algorithm = PcaAlgorithm::Svd,
                      const PcaNormalization normalization = PcaNormalization::MinMax,
                      const bool standardizeOrientation = true)
{
    output.clear();
    if (numRows == 0 || numDimensions == 0)
        return false;

    if (!loadBlock)
        throw std::invalid_argument("Streaming PCA requires a block loader");

    if (numDimensions > static_cast<std::size_t>(std::numeric_limits<Eigen::Index>::max()))
        throw std::length_error("Streaming PCA dimension count exceeds Eigen index capacity");

    if (numDimensions == 1)
    {
        numComponents = 1;
        output.resize(numRows);
        constexpr std::size_t blockRows = 512;
        std::vector<float> block(std::min(blockRows, numRows));
        for (std::size_t firstRow = 0; firstRow < numRows; firstRow += blockRows)
        {
            const auto rowCount = std::min(blockRows, numRows - firstRow);
            loadBlock(firstRow, rowCount, block.data());
            std::copy_n(block.data(), rowCount, output.data() + firstRow);
        }
        return true;
    }

    const auto maxComponents = std::min(numRows, numDimensions);
    const auto components = std::min(numComponents == 0 ? maxComponents : numComponents, maxComponents);
    numComponents = components;
    if (components == 0)
        return false;

    constexpr std::size_t maxPcaMatrixBytes = 512U * 1024U * 1024U;
    if (numDimensions > maxPcaMatrixBytes / sizeof(float) / numDimensions)
        throw std::length_error(
            "Streaming PCA working matrix exceeds its 512 MiB memory limit; select fewer input dimensions");
    if (numRows > output.max_size() / components)
        throw std::length_error("Streaming PCA output exceeds vector capacity");

    constexpr std::size_t maxBlockValues = 4U * 1024U * 1024U;
    const auto blockRows = std::min<std::size_t>(512, std::max<std::size_t>(1, maxBlockValues / numDimensions));
    const auto blockValueCount = detail::checkedElementCount(std::min(blockRows, numRows), numDimensions);
    std::vector<float> raw(blockValueCount);

    Eigen::VectorXd sums = Eigen::VectorXd::Zero(static_cast<Eigen::Index>(numDimensions));
    Eigen::VectorXf minima =
        Eigen::VectorXf::Constant(static_cast<Eigen::Index>(numDimensions), std::numeric_limits<float>::infinity());
    Eigen::VectorXf maxima =
        Eigen::VectorXf::Constant(static_cast<Eigen::Index>(numDimensions), -std::numeric_limits<float>::infinity());

    for (std::size_t firstRow = 0; firstRow < numRows; firstRow += blockRows)
    {
        const auto rowCount = std::min(blockRows, numRows - firstRow);
        loadBlock(firstRow, rowCount, raw.data());
        for (std::size_t row = 0; row < rowCount; ++row)
            for (std::size_t column = 0; column < numDimensions; ++column)
            {
                const auto value = raw[row * numDimensions + column];
                sums[static_cast<Eigen::Index>(column)] += value;
                minima[static_cast<Eigen::Index>(column)] = std::min(minima[static_cast<Eigen::Index>(column)], value);
                maxima[static_cast<Eigen::Index>(column)] = std::max(maxima[static_cast<Eigen::Index>(column)], value);
            }
    }

    Eigen::VectorXf offsets(static_cast<Eigen::Index>(numDimensions));
    Eigen::VectorXf scales = Eigen::VectorXf::Ones(static_cast<Eigen::Index>(numDimensions));
    for (std::size_t column = 0; column < numDimensions; ++column)
    {
        const auto index = static_cast<Eigen::Index>(column);
        const auto mean = static_cast<float>(sums[index] / numRows);
        offsets[index] = normalization == PcaNormalization::MinMax ? minima[index] : mean;
        if (normalization != PcaNormalization::None)
        {
            const auto range = maxima[index] - minima[index];
            if (range >= 0.0001f)
                scales[index] = range;
        }
    }

    Eigen::VectorXd normalizedSums = Eigen::VectorXd::Zero(static_cast<Eigen::Index>(numDimensions));
    for (std::size_t firstRow = 0; firstRow < numRows; firstRow += blockRows)
    {
        const auto rowCount = std::min(blockRows, numRows - firstRow);
        loadBlock(firstRow, rowCount, raw.data());
        for (std::size_t row = 0; row < rowCount; ++row)
            for (std::size_t column = 0; column < numDimensions; ++column)
            {
                float value = raw[row * numDimensions + column];
                const auto index = static_cast<Eigen::Index>(column);
                if (normalization != PcaNormalization::None)
                    value = (value - offsets[index]) / scales[index];
                normalizedSums[index] += value;
            }
    }

    Eigen::VectorXf normalizedMean(static_cast<Eigen::Index>(numDimensions));
    for (std::size_t column = 0; column < numDimensions; ++column)
        normalizedMean[static_cast<Eigen::Index>(column)] =
            static_cast<float>(normalizedSums[static_cast<Eigen::Index>(column)] / numRows);

    Eigen::MatrixXf rFactor;
    Eigen::MatrixXf covariance;
    if (algorithm == PcaAlgorithm::Covariance)
        covariance =
            Eigen::MatrixXf::Zero(static_cast<Eigen::Index>(numDimensions), static_cast<Eigen::Index>(numDimensions));

    for (std::size_t firstRow = 0; firstRow < numRows; firstRow += blockRows)
    {
        const auto rowCount = std::min(blockRows, numRows - firstRow);
        loadBlock(firstRow, rowCount, raw.data());
        Eigen::MatrixXf block(static_cast<Eigen::Index>(rowCount), static_cast<Eigen::Index>(numDimensions));
        for (std::size_t row = 0; row < rowCount; ++row)
            for (std::size_t column = 0; column < numDimensions; ++column)
            {
                float value = raw[row * numDimensions + column];
                const auto index = static_cast<Eigen::Index>(column);
                if (normalization != PcaNormalization::None)
                    value = (value - offsets[index]) / scales[index];
                block(static_cast<Eigen::Index>(row), index) = value - normalizedMean[index];
            }

        if (algorithm == PcaAlgorithm::Covariance)
        {
            covariance.noalias() += block.transpose() * block;
        }
        else
        {
            Eigen::MatrixXf stacked(rFactor.rows() + block.rows(), static_cast<Eigen::Index>(numDimensions));
            if (rFactor.rows() != 0)
                stacked.topRows(rFactor.rows()) = rFactor;
            stacked.bottomRows(block.rows()) = block;
            Eigen::HouseholderQR<Eigen::MatrixXf> qr(stacked);
            const Eigen::Index rows = std::min<Eigen::Index>(static_cast<Eigen::Index>(numDimensions), stacked.rows());
            rFactor = Eigen::MatrixXf::Zero(static_cast<Eigen::Index>(numDimensions),
                                            static_cast<Eigen::Index>(numDimensions));
            rFactor.topRows(rows) = qr.matrixQR().topRows(rows);
            for (Eigen::Index row = 0; row < rows; ++row)
                for (Eigen::Index column = 0;
                     column < std::min<Eigen::Index>(row, static_cast<Eigen::Index>(numDimensions)); ++column)
                    rFactor(row, column) = 0.0f;
        }
    }

    Eigen::MatrixXf principalComponents;
    if (algorithm == PcaAlgorithm::Covariance)
    {
        Eigen::SelfAdjointEigenSolver<Eigen::MatrixXf> solver(covariance);
        if (solver.info() != Eigen::Success)
            return false;
        principalComponents =
            solver.eigenvectors().rightCols(static_cast<Eigen::Index>(components)).rowwise().reverse();
    }
    else
    {
        Eigen::BDCSVD<Eigen::MatrixXf, Eigen::ComputeThinV> solver(rFactor);
        if (solver.info() != Eigen::Success)
            return false;
        principalComponents = solver.matrixV().leftCols(static_cast<Eigen::Index>(components));
    }

    output.resize(numRows * components);
    Eigen::VectorXf largestAbs = Eigen::VectorXf::Zero(static_cast<Eigen::Index>(components));
    Eigen::VectorXf orientation = Eigen::VectorXf::Ones(static_cast<Eigen::Index>(components));
    for (std::size_t firstRow = 0; firstRow < numRows; firstRow += blockRows)
    {
        const auto rowCount = std::min(blockRows, numRows - firstRow);
        loadBlock(firstRow, rowCount, raw.data());
        Eigen::MatrixXf block(static_cast<Eigen::Index>(rowCount), static_cast<Eigen::Index>(numDimensions));
        for (std::size_t row = 0; row < rowCount; ++row)
            for (std::size_t column = 0; column < numDimensions; ++column)
            {
                float value = raw[row * numDimensions + column];
                const auto index = static_cast<Eigen::Index>(column);
                if (normalization != PcaNormalization::None)
                    value = (value - offsets[index]) / scales[index];
                block(static_cast<Eigen::Index>(row), index) = value - normalizedMean[index];
            }
        const Eigen::MatrixXf projected = block * principalComponents;
        for (std::size_t row = 0; row < rowCount; ++row)
            for (std::size_t column = 0; column < components; ++column)
            {
                const auto value = projected(static_cast<Eigen::Index>(row), static_cast<Eigen::Index>(column));
                output[(firstRow + row) * components + column] = value;
                if (standardizeOrientation && std::abs(value) > largestAbs[static_cast<Eigen::Index>(column)])
                {
                    largestAbs[static_cast<Eigen::Index>(column)] = std::abs(value);
                    orientation[static_cast<Eigen::Index>(column)] = value >= 0.0f ? 1.0f : -1.0f;
                }
            }
    }

    if (standardizeOrientation)
        for (std::size_t row = 0; row < numRows; ++row)
            for (std::size_t column = 0; column < components; ++column)
                output[row * components + column] *= orientation[static_cast<Eigen::Index>(column)];
    return true;
}
} // namespace mv::streamed_point_data
