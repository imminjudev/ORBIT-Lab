#include "optimization/SpatialTemporalAnalyzer.hpp"
#include "optimization/SpatialGrid3D.hpp"

#include "satellite/OMMParser.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace orbit;

namespace
{
    template<class E, class F>
    bool rejects(F&& function)
    {
        try
        {
            function();
        }
        catch (const E&)
        {
            return true;
        }

        return false;
    }

    BenchmarkCase makeCase(
        const CatalogConjunctionResult& catalog
    )
    {
        BenchmarkCase result;

        result.catalog = catalog;

        result.report =
            ConjunctionRiskClassifier()
                .generate(result.catalog);

        return result;
    }

    SpatialTemporalAudit compare(
        const CachedAllPairsResult& baseline,
        const SpatialTemporalAnalysisResult& actual,
        const std::vector<OMM>& satellites
    )
    {
        return SpatialTemporalAnalyzer::audit(
            makeCase(baseline.catalog),
            makeCase(actual.catalog),
            actual,
            satellites
        );
    }
}

int main()
{
    std::size_t passed = 0;
    std::size_t total = 0;

    auto check =
        [&](const char* name, bool ok)
        {
            ++total;

            if (ok)
            {
                ++passed;
            }

            std::cout
                << "[" << name << "] "
                << (ok ? "PASS" : "FAIL")
                << "\n";
        };

    try
    {
        // --------------------------------
        // 1. 확장 반경 공식 검증
        // --------------------------------

        const double expanded =
            TemporalMotionBound::expandedRadiusKm(
                100.0,
                12.0,
                30.0,
                1.0e-6
            );

        check(
            "TEMPORAL RADIUS",
            expanded >= 460.000001 &&
            expanded < 460.000002
        );

        // --------------------------------
        // 2. 샘플 사이 접근 모델
        // --------------------------------

        const std::vector<SpatialPoint> endpoint{
            {1, Vector3(-180, 0, 0)},
            {2, Vector3(180, 0, 0)}
        };

        const std::vector<SpatialPoint> midpoint{
            {1, Vector3(0, 0, 0)},
            {2, Vector3(0, 0, 0)}
        };

        check(
            "BETWEEN SAMPLES ENCOUNTER",
            SpatialGrid3D::bruteForce(
                endpoint,
                100.0
            ).pairs.empty() &&

            SpatialGrid3D::bruteForce(
                endpoint,
                expanded
            ).pairs.size() == 1 &&

            SpatialGrid3D::bruteForce(
                midpoint,
                100.0
            ).pairs.size() == 1
        );

        // --------------------------------
        // 3. 실제 ISS 궤도 요소 기반 테스트
        // --------------------------------

        auto first =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            ).at(0);

        auto second = first;

        second.noradId =
            first.noradId + 1;

        second.name =
            "SYNTHETIC NEAR ORBIT";

        second.meanAnomaly =
            std::fmod(
                first.meanAnomaly + 1.0,
                360.0
            );

        auto third = first;

        third.noradId =
            first.noradId + 2;

        third.name =
            "SYNTHETIC FAR ORBIT";

        third.meanAnomaly =
            std::fmod(
                first.meanAnomaly + 180.0,
                360.0
            );

        const std::vector<OMM> satellites{
            first,
            second,
            third
        };

        const auto start =
            TimeUtils::parseISO8601(
                first.epoch
            );

        const auto end =
            start +
            std::chrono::seconds(600);

        SpatialTemporalAnalyzerConfig config;

        config.workerCount = 4;

        config.analysis.search.stepSeconds =
            30.0;

        config.analysis.search.timeTolerance =
            0.1;

        config.analysis.search.screeningThresholdKm =
            100.0;

        config.analysis.method =
            RefinementMethod::Bisection;

        // --------------------------------
        // 4. 기존 Cached All-Pairs 기준
        // --------------------------------

        const CachedAllPairsAnalyzer baselineAnalyzer(
            config.analysis,
            config.maxPayloadBytes
        );

        const auto baseline =
            baselineAnalyzer.analyze(
                satellites,
                start,
                end
            );

        // --------------------------------
        // 5. 속도 상한이 없는 경우
        // --------------------------------

        const auto full =
            SpatialTemporalAnalyzer(config)
                .analyze(
                    satellites,
                    start,
                    end
                );

        check(
            "NO BOUND FULL COVERAGE",
            full.isFullCoverage() &&
            full.screening.statistics
                .fallbackToAllPairs &&
            full.screening.candidates.size() == 3 &&
            full.catalog.pairs.size() == 3
        );

        check(
            "FULL COVERAGE EXACT AGREEMENT",
            compare(
                baseline,
                full,
                satellites
            ).passes() &&

            CachedAllPairsAnalyzer::sameWorkCounts(
                baseline.catalog.statistics,
                full.catalog.statistics
            ) &&

            baseline.getActualSGP4Calls() ==
                full.getActualSGP4Calls()
        );

        // --------------------------------
        // 6. 확장 반경 후보 선별
        // --------------------------------

        auto screenedConfig = config;

        screenedConfig.screening
            .assumedMaxSpeedKmS = 12.0;

        screenedConfig.screening.mode =
            SpatialScreeningMode::BruteForce;

        const auto screened =
            SpatialTemporalAnalyzer(screenedConfig)
                .analyze(
                    satellites,
                    start,
                    end
                );

        check(
            "CANDIDATE PRUNING",
            !screened.screening.statistics
                .fallbackToAllPairs &&

            screened.screening.candidates ==
                std::vector<CandidatePair>{{0, 1}} &&

            screened.screening.pruned.size() == 2
        );

        check(
            "CANDIDATE WORK_REDUCTION",
            full.catalog.statistics
                .coarseEvaluations == 63 &&

            screened.catalog.statistics
                .coarseEvaluations == 21 &&

            screened.pool.submitted == 1 &&
            screened.pool.completed == 1
        );

        const auto audit =
            compare(
                baseline,
                screened,
                satellites
            );

        check(
            "SCREENED ENCOUNTER AGREEMENT",
            audit.matchesAnalyzedResults() &&
            audit.missingPrunedSummaries == 2
        );

        check(
            "SGP4 ACCOUNTING",
            SpatialTemporalAnalyzer::validateAccounting(
                screened
            ) &&

            screened.getActualSGP4Calls() <=
                baseline.getActualSGP4Calls()
        );

        // --------------------------------
        // 7. Spatial Hash 후보 선별 일치
        // --------------------------------

        auto hashConfig = screenedConfig;

        hashConfig.screening.mode =
            SpatialScreeningMode::SpatialHash;

        const auto hashed =
            SpatialTemporalAnalyzer(hashConfig)
                .analyze(
                    satellites,
                    start,
                    end
                );

        check(
            "HASH BRUTE CANDIDATE AGREEMENT",
            hashed.screening.statistics.usedHash &&

            hashed.screening.candidates ==
                screened.screening.candidates &&

            hashed.screening.pruned ==
                screened.screening.pruned &&

            compare(
                baseline,
                hashed,
                satellites
            ).matchesAnalyzedResults()
        );

        // --------------------------------
        // 8. Auto 모드
        // --------------------------------

        auto autoConfig = screenedConfig;

        autoConfig.screening.mode =
            SpatialScreeningMode::Auto;

        const auto automatic =
            SpatialTemporalAnalyzer(autoConfig)
                .analyze(
                    satellites,
                    start,
                    end
                );

        check(
            "AUTO SMALL CATALOG",
            !automatic.screening.statistics
                .usedHash &&

            automatic.screening.candidates ==
                screened.screening.candidates
        );

        // --------------------------------
        // 9. 잘못된 속도 상한
        // --------------------------------

        auto lowBoundConfig = screenedConfig;

        lowBoundConfig.screening
            .assumedMaxSpeedKmS = 0.1;

        const auto fallback =
            SpatialTemporalAnalyzer(lowBoundConfig)
                .analyze(
                    satellites,
                    start,
                    end
                );

        check(
            "SPEED BOUND VIOLATION FALLBACK",
            fallback.isFullCoverage() &&
            fallback.screening.statistics
                .fallbackToAllPairs &&

            compare(
                baseline,
                fallback,
                satellites
            ).passes()
        );

        // --------------------------------
        // 10. 후보 0개
        // --------------------------------

        const std::vector<OMM> farOnly{
            first,
            third
        };

        const auto noCandidates =
            SpatialTemporalAnalyzer(screenedConfig)
                .analyze(
                    farOnly,
                    start,
                    end
                );

        check(
            "ZERO CANDIDATES",
            noCandidates.screening.candidates.empty() &&
            noCandidates.screening.pruned.size() == 1 &&
            noCandidates.catalog.encounters.empty() &&
            noCandidates.catalog.pairs.empty() &&
            noCandidates.pool.submitted == 0 &&
            noCandidates.directSGP4Calls == 0 &&
            SpatialTemporalAnalyzer::validateAccounting(
                noCandidates
            )
        );

        // --------------------------------
        // 11. 실제 정밀 접근 결과가 있는 경우
        // --------------------------------

        auto encounterConfig = screenedConfig;

        encounterConfig.analysis.search
            .screeningThresholdKm = 20000.0;

        const auto encounterBaseline =
            CachedAllPairsAnalyzer(
                encounterConfig.analysis
            ).analyze(
                satellites,
                start,
                end
            );

        const auto encounters =
            SpatialTemporalAnalyzer(encounterConfig)
                .analyze(
                    satellites,
                    start,
                    end
                );

        check(
            "RESOLVED ENCOUNTERS PRESERVED",
            !encounters.catalog.encounters.empty() &&
            encounters.isFullCoverage() &&

            compare(
                encounterBaseline,
                encounters,
                satellites
            ).passes()
        );

        // --------------------------------
        // 12. 마지막 부분 시간 구간
        // --------------------------------

        const auto partial =
            SpatialTemporalAnalyzer(screenedConfig)
                .analyze(
                    satellites,
                    start,
                    start + std::chrono::seconds(65)
                );

        check(
            "PARTIAL FINAL TIME STEP",
            partial.cacheStatistics.sampleCount == 4 &&
            partial.screening.statistics
                .maxStepSeconds == 30.0 &&
            SpatialTemporalAnalyzer::validateAccounting(
                partial
            )
        );

        // --------------------------------
        // 13. Plateau 보존
        // --------------------------------

        auto duplicateOrbit = first;

        duplicateOrbit.noradId =
            first.noradId + 10;

        duplicateOrbit.name =
            "SYNTHETIC IDENTICAL ORBIT";

        const std::vector<OMM> identical{
            first,
            duplicateOrbit
        };

        const auto plateau =
            SpatialTemporalAnalyzer(screenedConfig)
                .analyze(
                    identical,
                    start,
                    end
                );

        check(
            "PLATEAU PRESERVATION",
            plateau.screening.candidates.size() == 1 &&
            plateau.catalog.encounters.empty() &&
            plateau.catalog.unresolved.size() == 1 &&
            plateau.catalog.statistics
                .sampledPlateaus == 1
        );

        // --------------------------------
        // 14. Worker 개수에 따른 정확성
        // --------------------------------

        bool workerAgreement = true;

        for (std::size_t workers : {1, 2, 4, 8})
        {
            auto workerConfig = encounterConfig;

            workerConfig.workerCount = workers;

            const auto result =
                SpatialTemporalAnalyzer(workerConfig)
                    .analyze(
                        satellites,
                        start,
                        end
                    );

            if (!compare(
                    encounterBaseline,
                    result,
                    satellites
                ).passes())
            {
                workerAgreement = false;
            }
        }

        check(
            "WORKER COUNT AGREEMENT",
            workerAgreement
        );

        // --------------------------------
        // 15. Isolated 실행 결과
        // --------------------------------

        auto isolatedConfig = encounterConfig;

        isolatedConfig.isolatedSGP4 = true;

        const auto isolated =
            SpatialTemporalAnalyzer(isolatedConfig)
                .analyze(
                    satellites,
                    start,
                    end
                );

        check(
            "ISOLATED AGREEMENT",
            compare(
                encounterBaseline,
                isolated,
                satellites
            ).passes()
        );

        // --------------------------------
        // 16. Ternary Search 지원
        // --------------------------------

        auto ternaryConfig = encounterConfig;

        ternaryConfig.analysis.method =
            RefinementMethod::TernarySearch;

        const auto ternaryBaseline =
            CachedAllPairsAnalyzer(
                ternaryConfig.analysis
            ).analyze(
                satellites,
                start,
                end
            );

        const auto ternary =
            SpatialTemporalAnalyzer(ternaryConfig)
                .analyze(
                    satellites,
                    start,
                    end
                );

        check(
            "TERNARY SEARCH AGREEMENT",
            compare(
                ternaryBaseline,
                ternary,
                satellites
            ).passes()
        );

        // --------------------------------
        // 17. 미해결 결과 누락 감사
        // --------------------------------

        // 인위적으로 제외된 쌍의 미해결 레코드를
        // 기준 결과에 추가하여 Audit 정책 검증.
        auto referenceCase =
            makeCase(baseline.catalog);

        RefinementResult unresolved;

        unresolved.event.primaryNoradId =
            first.noradId;

        unresolved.event.secondaryNoradId =
            third.noradId;

        unresolved.coarseMinimum.primaryNoradId =
            first.noradId;

        unresolved.coarseMinimum.secondaryNoradId =
            third.noradId;

        unresolved.coarseMinimum.timestamp = start;
        unresolved.coarseMinimum.distance = 10000.0;

        unresolved.method =
            RefinementMethod::SampledPlateau;

        referenceCase.report.unresolved.push_back(
            unresolved
        );

        const auto missingAudit =
            SpatialTemporalAnalyzer::audit(
                referenceCase,
                makeCase(screened.catalog),
                screened,
                satellites
            );

        check(
            "MISSING UNRESOLVED DETECTED",
            missingAudit.missingPrunedUnresolved ==
                audit.missingPrunedUnresolved + 1 &&

            !missingAudit.passes()
        );

        // --------------------------------
        // 18. 잘못된 속도 상한 거부
        // --------------------------------

        check(
            "INVALID SPEED BOUND",
            rejects<std::invalid_argument>(
                [&]
                {
                    auto invalid = config;

                    invalid.screening
                        .assumedMaxSpeedKmS = -1.0;

                    const SpatialTemporalAnalyzer a(
                        invalid
                    );
                }
            )
        );

        // --------------------------------
        // 19. Worker 설정 오류
        // --------------------------------

        check(
            "INVALID WORKER COUNT",
            rejects<std::invalid_argument>(
                [&]
                {
                    auto invalid = config;

                    invalid.workerCount = 0;

                    const SpatialTemporalAnalyzer a(
                        invalid
                    );
                }
            )
        );

        // --------------------------------
        // 20. 잘못된 시간 구간
        // --------------------------------

        check(
            "INVALID INTERVAL",
            rejects<std::invalid_argument>(
                [&]
                {
                    SpatialTemporalAnalyzer(config)
                        .analyze(
                            satellites,
                            end,
                            start
                        );
                }
            )
        );

        // --------------------------------
        // 21. 중복 위성 ID
        // --------------------------------

        check(
            "DUPLICATE NORAD ID",
            rejects<std::invalid_argument>(
                [&]
                {
                    SpatialTemporalAnalyzer(config)
                        .analyze(
                            {first, first},
                            start,
                            end
                        );
                }
            )
        );

        // --------------------------------
        // 22. 캐시 메모리 제한
        // --------------------------------

        check(
            "CACHE MEMORY LIMIT",
            rejects<std::length_error>(
                [&]
                {
                    auto invalid = config;

                    invalid.maxPayloadBytes = 1;

                    SpatialTemporalAnalyzer(invalid)
                        .analyze(
                            satellites,
                            start,
                            end
                        );
                }
            )
        );

        std::cout
            << "\n[SPATIAL TEMPORAL STATISTICS]\n"

            << "Total Pairs: "
            << screened.screening.statistics
                .totalPairs << "\n"

            << "Candidate Pairs: "
            << screened.screening.statistics
                .candidatePairs << "\n"

            << "Pruned Pairs: "
            << screened.screening.statistics
                .prunedPairs << "\n"

            << "Expanded Radius: "
            << screened.screening.statistics
                .expandedRadiusKm << " km\n"

            << "Full Coarse Evaluations: "
            << full.catalog.statistics
                .coarseEvaluations << "\n"

            << "Screened Coarse Evaluations: "
            << screened.catalog.statistics
                .coarseEvaluations << "\n"

            << "Baseline SGP4 Calls: "
            << baseline.getActualSGP4Calls() << "\n"

            << "Screened SGP4 Calls: "
            << screened.getActualSGP4Calls() << "\n"

            << "Pruned Unresolved in Baseline: "
            << audit.missingPrunedUnresolved << "\n"

            << "\n====================================\n"
            << "      SPATIAL TEMPORAL TEST\n"
            << "====================================\n"

            << "Passed: "
            << passed << " / " << total << "\n";

        return passed == total ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "[ERROR] "
            << error.what()
            << "\n";

        return 1;
    }
}