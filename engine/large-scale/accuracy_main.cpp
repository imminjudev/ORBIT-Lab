#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <new>
#include <stdexcept>
#include <string>
#include <unordered_set>

using namespace orbit;

namespace
{
    using StateVector = std::array<double, 6>;

    constexpr std::int32_t Success = 0;
    constexpr std::int32_t InitializationFailed = -1;
    constexpr std::int32_t UnknownError = -2;
    constexpr std::int32_t NonFiniteResult = -3;

    static_assert(sizeof(double) == 8);
    static_assert(sizeof(std::int32_t) == 4);
    static_assert(sizeof(std::uint32_t) == 4);

    static_assert(
        std::numeric_limits<double>::is_iec559
    );

    static_assert(
        std::endian::native == std::endian::little
    );

    std::uint32_t positiveInteger(
        const std::string& text
    )
    {
        if (
            text.empty() ||
            text.find_first_not_of("0123456789")
                != std::string::npos
        )
        {
            throw std::invalid_argument(
                "Invalid integer"
            );
        }

        const auto value = std::stoull(text);

        if (value == 0 || value > 259200)
        {
            throw std::invalid_argument(
                "Integer outside supported range"
            );
        }

        return static_cast<std::uint32_t>(value);
    }

    StateVector invalidState()
    {
        StateVector values{};

        values.fill(
            std::numeric_limits<double>::quiet_NaN()
        );

        return values;
    }

    std::int32_t classifyError(
        const std::string& message
    )
    {
        constexpr const char* prefix =
            "SGP4 propagation failed. Error: ";

        if (message.starts_with(prefix))
        {
            const auto text = message.substr(
                std::string(prefix).size()
            );

            if (
                text.size() == 1 &&
                text[0] >= '1' &&
                text[0] <= '6'
            )
            {
                return text[0] - '0';
            }
        }

        if (message == "Non-finite SGP4 result")
        {
            return NonFiniteResult;
        }

        return UnknownError;
    }

    template<typename T>
    void writeValue(
        std::ofstream& output,
        const T& value
    )
    {
        output.write(
            reinterpret_cast<const char*>(&value),
            sizeof(T)
        );
    }

    void writeState(
        std::ofstream& output,
        std::int32_t noradId,
        std::uint32_t offset,
        std::int32_t status,
        const StateVector& values
    )
    {
        writeValue(output, noradId);
        writeValue(output, offset);
        writeValue(output, status);

        for (const auto value : values)
        {
            writeValue(output, value);
        }
    }
}

int main(int argc, char* argv[])
{
    try
    {
        if (argc != 6)
        {
            throw std::invalid_argument(
                "Usage: accuracy_engine "
                "<omm_csv> <start_utc> "
                "<duration_seconds> "
                "<step_seconds> <output_bin>"
            );
        }

        const auto start =
            TimeUtils::parseISO8601(argv[2]);

        const auto duration =
            positiveInteger(argv[3]);

        const auto step =
            positiveInteger(argv[4]);

        const std::filesystem::path outputPath =
            argv[5];

        if (
            step > duration ||
            duration % step != 0
        )
        {
            throw std::invalid_argument(
                "Duration must be divisible by step"
            );
        }

        if (std::filesystem::exists(outputPath))
        {
            throw std::runtime_error(
                "Output file already exists"
            );
        }

        const auto records =
            OMMParser::loadFromFile(argv[1]);

        if (
            records.empty() ||
            records.size() > 100000
        )
        {
            throw std::runtime_error(
                "Unsupported object count"
            );
        }

        const std::uint64_t frames =
            duration / step + 1;

        const std::uint64_t samples =
            frames * records.size();

        const auto parent =
            outputPath.has_parent_path()
                ? outputPath.parent_path()
                : std::filesystem::current_path();

        if (
            std::filesystem::space(parent).available
                < samples * 60
        )
        {
            throw std::runtime_error(
                "Insufficient disk space"
            );
        }

        std::ofstream output(
            outputPath,
            std::ios::binary
        );

        output.exceptions(
            std::ios::failbit |
            std::ios::badbit
        );

        std::unordered_set<int> identifiers;

        identifiers.reserve(records.size());

        std::uint64_t successful = 0;
        std::uint64_t failed = 0;
        std::size_t processed = 0;

        std::cout
            << "====================================\n"
            << " ORBIT-Lab Accuracy Engine\n"
            << "====================================\n"
            << "Objects: " << records.size() << '\n'
            << "Frames: " << frames << '\n'
            << "Samples: " << samples << '\n';

        for (const auto& record : records)
        {
            if (!identifiers.insert(
                record.noradId
            ).second)
            {
                throw std::runtime_error(
                    "Duplicate NORAD ID"
                );
            }

            SGP4Propagator propagator;

            bool initialized = false;

            try
            {
                propagator.initialize(record);

                initialized = true;
            }
            catch (const std::bad_alloc&)
            {
                throw;
            }
            catch (const std::exception&)
            {
                initialized = false;
            }

            for (
                std::uint32_t offset = 0;
                offset <= duration;
                offset += step
            )
            {
                auto values = invalidState();

                std::int32_t status =
                    InitializationFailed;

                if (initialized)
                {
                    try
                    {
                        const auto timestamp =
                            start +
                            std::chrono::seconds(offset);

                        const auto state =
                            propagator.propagate(timestamp);

                        values = {
                            state.position.getX(),
                            state.position.getY(),
                            state.position.getZ(),

                            state.velocity.getX(),
                            state.velocity.getY(),
                            state.velocity.getZ()
                        };

                        status = Success;
                    }
                    catch (const std::bad_alloc&)
                    {
                        throw;
                    }
                    catch (const std::exception& error)
                    {
                        status = classifyError(
                            error.what()
                        );
                    }
                }

                writeState(
                    output,
                    static_cast<std::int32_t>(
                        record.noradId
                    ),
                    offset,
                    status,
                    values
                );

                if (status == Success)
                {
                    ++successful;
                }
                else
                {
                    ++failed;
                }
            }

            ++processed;

            if (
                processed % 5000 == 0 ||
                processed == records.size()
            )
            {
                std::cout
                    << "[PROGRESS] "
                    << processed
                    << " / "
                    << records.size()
                    << '\n';
            }
        }

        output.close();

        std::cout
            << "Successful: " << successful << '\n'
            << "Failed: " << failed << '\n'
            << "Output: " << outputPath.string() << '\n'
            << "Export: SUCCESS\n";

        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "[ERROR] "
            << error.what()
            << '\n';

        return 1;
    }
}