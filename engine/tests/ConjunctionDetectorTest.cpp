
#include <iostream>
#include <vector>
#include <string>
#include <sstream>
#include <exception>
#include <stdexcept>
#include <initializer_list>

#include "core/TimeUtils.hpp"
#include "core/Vector3.hpp"

#include "satellite/OMMParser.hpp"

#include "conjunction/ConjunctionDetector.hpp"

using namespace orbit;

// 가상 거리 데이터로 테스트 샘플 생성
std::vector<RelativeMotion> createSamples(
    std::initializer_list<double> distances
)
{
    const auto start =
        TimeUtils::parseISO8601(
            "2026-11-27T00:00:00Z"
        );

    std::vector<RelativeMotion> samples;

    std::size_t index = 0;

    for (double distance : distances)
    {
        RelativeMotion sample;

        sample.primaryNoradId = 10001;
        sample.secondaryNoradId = 10002;

        sample.timestamp =
            TimeUtils::addMinutes(
                start,
                static_cast<double>(index) * 0.5
            );

        sample.distance = distance;

        sample.relativePosition =
            Vector3(distance, 0.0, 0.0);

        samples.push_back(sample);

        ++index;
    }

    return samples;
}

int main()
{
    std::size_t passed = 0;
    std::size_t total = 0;

    auto check =
        [&](const std::string& name, bool success)
    {
        ++total;

        if (success)
        {
            ++passed;
        }

        std::cout
            << "[" << name << "] "
            << (success ? "PASS" : "FAIL")
            << "\n";
    };

    try
    {
        ConjunctionSearchConfig config;

        config.stepSeconds = 30.0;
        config.screeningThresholdKm = 100.0;
        config.timeTolerance = 0.1;

        ConjunctionDetector detector(config);

        // --------------------------------
        // 1. 여러 지역 최솟값 탐색
        // --------------------------------

        const auto result =
            detector.analyzeSamples(
                createSamples({
                    200.0,
                    80.0,
                    30.0,
                    70.0,
                    180.0,
                    50.0,
                    20.0,
                    90.0,
                    200.0
                })
            );

        check(
            "MULTIPLE LOCAL MINIMA",
            result.localMinima.size() == 2 &&
            result.localMinima[0].minimumIndex == 2 &&
            result.localMinima[1].minimumIndex == 6 &&
            result.localMinima[0].leftIndex == 1 &&
            result.localMinima[0].rightIndex == 3 &&
            result.localMinima[1].leftIndex == 5 &&
            result.localMinima[1].rightIndex == 7
        );

        // --------------------------------
        // 2. 여러 기준 거리 후보 구간
        // --------------------------------

        check(
            "MULTIPLE SCREENING WINDOWS",
            result.screeningWindows.size() == 2 &&
            result.screeningWindows[0].startIndex == 1 &&
            result.screeningWindows[0].endIndex == 3 &&
            result.screeningWindows[0].minimumIndex == 2 &&
            result.screeningWindows[1].startIndex == 5 &&
            result.screeningWindows[1].endIndex == 7 &&
            result.screeningWindows[1].minimumIndex == 6
        );

        // --------------------------------
        // 3. 전체 최소 및 최대 거리
        // --------------------------------

        check(
            "GLOBAL SAMPLE EXTREMA",
            result.minimumIndex == 6 &&
            result.getMinimum().distance == 20.0 &&
            result.maximumIndex == 0 &&
            result.getMaximum().distance == 200.0
        );

        // --------------------------------
        // 4. 평탄 최솟값 구간
        // --------------------------------

        const auto plateau =
            detector.analyzeSamples(
                createSamples({
                    200.0, 30.0, 30.0,
                    30.0, 200.0
                })
            );

        check(
            "PLATEAU MINIMUM",
            plateau.localMinima.size() == 1 &&
            plateau.localMinima[0].isPlateau() &&
            plateau.localMinima[0].minimumIndex == 2 &&
            plateau.localMinima[0].plateauStartIndex == 1 &&
            plateau.localMinima[0].plateauEndIndex == 3 &&
            plateau.localMinima[0].leftIndex == 0 &&
            plateau.localMinima[0].rightIndex == 4 &&
            !plateau.localMinima[0].minimumAtBoundary
        );

        // --------------------------------
        // 5. 전체 거리값 동일
        // --------------------------------

        const auto flat =
            detector.analyzeSamples(
                createSamples({
                    0.0, 0.0, 0.0, 0.0
                })
            );

        check(
            "CONSTANT DISTANCE",
            flat.localMinima.size() == 1 &&
            flat.localMinima[0].isPlateau() &&
            flat.localMinima[0].minimumAtBoundary &&
            flat.localMinima[0].plateauStartIndex == 0 &&
            flat.localMinima[0].plateauEndIndex == 3 &&
            flat.screeningWindows.size() == 1 &&
            flat.screeningWindows[0].clippedAtStart &&
            flat.screeningWindows[0].clippedAtEnd
        );

        // --------------------------------
        // 6. 탐색 경계의 최솟값
        // --------------------------------

        const auto decreasing =
            detector.analyzeSamples(
                createSamples({
                    300.0, 200.0, 150.0, 50.0
                })
            );

        const auto increasing =
            detector.analyzeSamples(
                createSamples({
                    50.0, 150.0, 200.0, 300.0
                })
            );

        check(
            "BOUNDARY MINIMA",
            decreasing.localMinima.size() == 1 &&
            decreasing.localMinima[0].minimumIndex == 3 &&
            decreasing.localMinima[0].minimumAtBoundary &&
            increasing.localMinima.size() == 1 &&
            increasing.localMinima[0].minimumIndex == 0 &&
            increasing.localMinima[0].minimumAtBoundary
        );

        // --------------------------------
        // 7. 단일 샘플 기준 거리 충족
        // --------------------------------

        const auto single =
            detector.analyzeSamples(
                createSamples({
                    200.0, 100.0, 200.0
                })
            );

        check(
            "SINGLE THRESHOLD SAMPLE",
            single.screeningWindows.size() == 1 &&
            single.screeningWindows[0].startIndex == 1 &&
            single.screeningWindows[0].endIndex == 1
        );

        // --------------------------------
        // 8. 기준 거리 외부 최솟값 보존
        // --------------------------------

        const auto outside =
            detector.analyzeSamples(
                createSamples({
                    300.0, 120.0, 300.0
                })
            );

        check(
            "PRESERVE OUTSIDE MINIMUM",
            outside.screeningWindows.empty() &&
            outside.localMinima.size() == 1 &&
            outside.localMinima[0].minimumIndex == 1
        );

        // --------------------------------
        // 9. 잘못된 시간순 입력 검사
        // --------------------------------

        bool timeRejected = false;

        try
        {
            auto invalid = createSamples({
                200.0, 100.0
            });

            invalid[1].timestamp =
                invalid[0].timestamp;

            detector.analyzeSamples(invalid);
        }
        catch (const std::invalid_argument&)
        {
            timeRejected = true;
        }

        check(
            "INVALID SAMPLE TIMESTAMPS",
            timeRejected
        );

        // --------------------------------
        // 10. 잘못된 탐색 설정 검사
        // --------------------------------

        bool configRejected = false;

        try
        {
            ConjunctionSearchConfig invalid;

            invalid.stepSeconds = 0.0;

            const ConjunctionDetector
                invalidDetector(invalid);

            (void)invalidDetector;
        }
        catch (const std::invalid_argument&)
        {
            configRejected = true;
        }

        check(
            "INVALID SEARCH CONFIG",
            configRejected
        );

        // --------------------------------
        // 11. CSV 출력 테스트
        // --------------------------------

        std::ostringstream csv;

        ConjunctionDetector::writeCSV(
            result,
            csv
        );

        const auto text = csv.str();

        check(
            "CSV EXPORT",
            text.find("utc,elapsed_seconds,") == 0 &&
            text.find("distance_km,") != std::string::npos &&
            text.find("20.00000000") != std::string::npos
        );

        // --------------------------------
        // 12. SGP4 연동 및 종료 시각 테스트
        // --------------------------------

        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        auto first = records.at(0);
        auto second = first;

        // 동일 궤도 요소를 가진 가상의 별도 객체
        second.noradId = first.noradId + 1;
        second.name = "SYNTHETIC COPY";

        SGP4Propagator primary;
        SGP4Propagator secondary;

        primary.initialize(first);
        secondary.initialize(second);

        const auto start = primary.getEpoch();

        // 30초 간격으로 나누어떨어지지 않는 기간
        const auto end =
            TimeUtils::addMinutes(
                start,
                95.0 / 60.0
            );

        const auto integration =
            detector.scan(
                primary,
                secondary,
                start,
                end
            );

        check(
            "SGP4 ENDPOINT INTEGRATION",
            integration.getSampleCount() == 5 &&
            integration.samples.front().timestamp == start &&
            integration.samples.back().timestamp == end &&
            integration.getMaximum().distance <= 1e-9 &&
            integration.localMinima.size() == 1 &&
            integration.screeningWindows.size() == 1
        );

        // --------------------------------
        // 13. 최대 샘플 개수 제한
        // --------------------------------

        bool limitRejected = false;

        try
        {
            auto limitedConfig = config;

            limitedConfig.maxSamples = 2;

            ConjunctionDetector limited(
                limitedConfig
            );

            limited.scan(
                primary,
                secondary,
                start,
                end
            );
        }
        catch (const std::runtime_error&)
        {
            limitRejected = true;
        }

        check(
            "SAMPLE LIMIT",
            limitRejected
        );

        std::cout << "\n";
        std::cout
            << "====================================\n";
        std::cout
            << "    CONJUNCTION DETECTOR SUMMARY   \n";
        std::cout
            << "====================================\n";

        std::cout << "Passed: "
                  << passed
                  << " / "
                  << total
                  << "\n";

        return passed == total ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what()
                  << "\n";

        return 1;
    }
}
