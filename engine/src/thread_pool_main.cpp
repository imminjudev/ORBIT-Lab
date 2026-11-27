#include "optimization/ThreadPool.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <string>

using namespace orbit;

namespace
{
    using Clock = std::chrono::steady_clock;

    // --------------------------------
    // 1. 실행 시간 계산
    // --------------------------------

    double elapsedMs(Clock::time_point start)
    {
        return std::chrono::duration<double, std::milli>(
            Clock::now() - start
        ).count();
    }

    // --------------------------------
    // 2. 입력값 검증
    // --------------------------------

    std::size_t parseCount(
        const std::string& text,
        std::size_t low,
        std::size_t high
    )
    {
        if (
            text.empty() ||
            text.find_first_not_of("0123456789")
                != std::string::npos
        )
        {
            throw std::invalid_argument(
                "Expected positive integer: " + text
            );
        }

        const auto value =
            std::stoull(text);

        if (value < low || value > high)
        {
            throw std::invalid_argument(
                "Argument outside permitted range: "
                + text
            );
        }

        return static_cast<std::size_t>(
            value
        );
    }

    // --------------------------------
    // 3. CPU 연산 부하 생성
    // --------------------------------

    // 결정적인 정수 연산 부하
    // 실제 SGP4 계산은 아님
    std::uint64_t workload(
        std::size_t taskId,
        std::size_t iterations
    )
    {
        std::uint64_t x =
            static_cast<std::uint64_t>(taskId) + 1;

        for (std::size_t i = 0;
             i < iterations;
             ++i)
        {
            x ^= x >> 12;
            x ^= x << 25;
            x ^= x >> 27;

            x *= 2685821657736338717ULL;
        }

        return x;
    }

    // --------------------------------
    // 4. 벤치마크 결과 구조체
    // --------------------------------

    struct Run
    {
        std::vector<std::uint64_t> values;

        double ms{0};
    };

    // --------------------------------
    // 5. 순차 실행
    // --------------------------------

    Run runSequential(
        std::size_t tasks,
        std::size_t iterations
    )
    {
        const auto start =
            Clock::now();

        Run result;

        result.values.reserve(tasks);

        for (std::size_t i = 0;
             i < tasks;
             ++i)
        {
            result.values.push_back(
                workload(i, iterations)
            );
        }

        result.ms =
            elapsedMs(start);

        return result;
    }

    // --------------------------------
    // 6. ThreadPool 기반 병렬 실행
    // --------------------------------

    Run runParallel(
        ThreadPool& pool,
        std::size_t tasks,
        std::size_t iterations
    )
    {
        const auto start =
            Clock::now();

        std::vector<
            std::future<std::uint64_t>
        > futures;

        futures.reserve(tasks);

        // 모든 작업을 ThreadPool에 등록
        for (std::size_t i = 0;
             i < tasks;
             ++i)
        {
            futures.push_back(
                pool.submit(
                    workload,
                    i,
                    iterations
                )
            );
        }

        Run result;

        result.values.reserve(tasks);

        // 결과는 작업 등록 순서대로 수집
        // 실제 작업 실행 및 완료 순서는 다를 수 있음
        for (auto& future : futures)
        {
            result.values.push_back(
                future.get()
            );
        }

        // 내부 작업 완료 통계 갱신까지 대기
        pool.waitIdle();

        result.ms =
            elapsedMs(start);

        return result;
    }

    // --------------------------------
    // 7. 반복 측정 통계 계산
    // --------------------------------

    double printTiming(
        const char* name,
        std::vector<double> samples
    )
    {
        const double mean =
            std::accumulate(
                samples.begin(),
                samples.end(),
                0.0
            ) / samples.size();

        double variance = 0.0;

        for (double ms : samples)
        {
            variance +=
                (ms - mean) * (ms - mean);
        }

        std::sort(
            samples.begin(),
            samples.end()
        );

        const auto mid =
            samples.size() / 2;

        const double median =
            samples.size() % 2
                ? samples[mid]
                : (
                    samples[mid - 1] +
                    samples[mid]
                  ) / 2.0;

        std::cout
            << "\n[" << name << "]\n"

            << "Mean: "
            << mean << " ms\n"

            << "Median: "
            << median << " ms\n"

            << "Sample StdDev: "
            << std::sqrt(
                variance / (samples.size() - 1)
            ) << " ms\n"

            << "Min / Max: "
            << samples.front() << " / "
            << samples.back() << " ms\n";

        return mean;
    }
}

int main(int argc, char* argv[])
{
    try
    {
        // --------------------------------
        // 8. 명령줄 인자 처리
        // --------------------------------

        if (argc > 5)
        {
            throw std::invalid_argument(
                "Usage: thread_pool_engine "
                "[workers] [tasks] "
                "[iterations] [repetitions]"
            );
        }

        const auto workers =
            argc > 1
                ? parseCount(
                    argv[1],
                    1,
                    ThreadPool::MaxWorkers
                  )
                : std::min<std::size_t>(
                    8,
                    ThreadPool::defaultWorkerCount()
                  );

        const auto tasks =
            argc > 2
                ? parseCount(
                    argv[2],
                    1,
                    4096
                  )
                : 128;

        const auto iterations =
            argc > 3
                ? parseCount(
                    argv[3],
                    1,
                    10000000
                  )
                : 200000;

        const auto repetitions =
            argc > 4
                ? parseCount(
                    argv[4],
                    2,
                    100
                  )
                : 10;

        // 지나치게 큰 단일 실행 부하 방지
        if (tasks > 100000000 / iterations)
        {
            throw std::invalid_argument(
                "Workload exceeds "
                "100 million iterations per run"
            );
        }

        // --------------------------------
        // 9. 실험 환경 출력
        // --------------------------------

        std::cout
            << std::fixed
            << std::setprecision(6)

            << "ORBIT Lab - ThreadPool Benchmark\n"

            << "Hardware Thread Hint: "
            << std::thread::hardware_concurrency()
            << "\n"

            << "Workers: "
            << workers << "\n"

            << "Tasks Per Run: "
            << tasks << "\n"

            << "Iterations Per Task: "
            << iterations << "\n"

            << "Repetitions Per Mode: "
            << repetitions << "\n";

        // --------------------------------
        // 10. ThreadPool 생성 시간 측정
        // --------------------------------

        const auto creationStart =
            Clock::now();

        ThreadPool pool(workers);

        const auto startupMs =
            elapsedMs(creationStart);

        // --------------------------------
        // 11. Warm-up 및 기준 결과
        // --------------------------------

        const auto reference =
            runSequential(
                tasks,
                iterations
            );

        const auto warmup =
            runParallel(
                pool,
                tasks,
                iterations
            );

        bool allPassed =
            reference.values == warmup.values;

        std::size_t passed = 0;

        std::vector<double>
            sequentialTimes;

        std::vector<double>
            parallelTimes;

        // --------------------------------
        // 12. 반복 벤치마크
        // --------------------------------

        for (std::size_t r = 0;
             r < repetitions;
             ++r)
        {
            Run sequential;
            Run parallel;

            // 실행 순서 교대
            if (r % 2 == 0)
            {
                sequential =
                    runSequential(
                        tasks,
                        iterations
                    );

                parallel =
                    runParallel(
                        pool,
                        tasks,
                        iterations
                    );
            }
            else
            {
                parallel =
                    runParallel(
                        pool,
                        tasks,
                        iterations
                    );

                sequential =
                    runSequential(
                        tasks,
                        iterations
                    );
            }

            // 모든 개별 작업 결과를 비교
            const bool ok =
                sequential.values ==
                    reference.values &&
                parallel.values ==
                    reference.values;

            if (ok)
            {
                ++passed;
            }

            allPassed = allPassed && ok;

            sequentialTimes.push_back(
                sequential.ms
            );

            parallelTimes.push_back(
                parallel.ms
            );
        }

        // --------------------------------
        // 13. ThreadPool 종료 시간 측정
        // --------------------------------

        const auto shutdownStart =
            Clock::now();

        pool.shutdown();

        const auto shutdownMs =
            elapsedMs(shutdownStart);

        // --------------------------------
        // 14. 작업 통계 검증
        // --------------------------------

        const auto stats =
            pool.getStatistics();

        // Warm-up 1회 포함
        const auto expected =
            tasks * (repetitions + 1);

        const bool accounting =
            stats.submitted == expected &&
            stats.completed == expected &&
            stats.active == 0 &&
            stats.queued == 0 &&
            !stats.accepting &&
            stats.peakActive <= workers;

        allPassed =
            allPassed && accounting;

        // --------------------------------
        // 15. 성능 통계
        // --------------------------------

        const auto sequentialMean =
            printTiming(
                "SEQUENTIAL",
                sequentialTimes
            );

        const auto parallelMean =
            printTiming(
                "THREAD POOL",
                parallelTimes
            );

        std::cout
            << "\n[PERFORMANCE]\n"

            << "Pool Construction: "
            << startupMs << " ms\n"

            << "Pool Shutdown: "
            << shutdownMs << " ms\n";

        if (parallelMean > 0)
        {
            const auto speedup =
                sequentialMean / parallelMean;

            std::cout
                << "Mean Speedup: "
                << speedup << " x\n"

                << "Parallel Efficiency: "
                << speedup / workers * 100.0
                << " %\n";
        }

        // --------------------------------
        // 16. ThreadPool 통계
        // --------------------------------

        std::cout
            << "\n[POOL STATISTICS - INCLUDING WARMUP]\n"

            << "Submitted: "
            << stats.submitted << "\n"

            << "Completed: "
            << stats.completed << "\n"

            << "Peak Active: "
            << stats.peakActive << "\n"

            << "Peak Queued: "
            << stats.peakQueued << "\n"

            << "Active: "
            << stats.active << "\n"

            << "Queued: "
            << stats.queued << "\n";

        // --------------------------------
        // 17. 최종 검증
        // --------------------------------

        std::cout
            << "\n[VALIDATION]\n"

            << "Exact Result Agreement: "
            << passed << " / "
            << repetitions << "\n"

            << "Task Accounting: "
            << (accounting ? "PASS" : "FAIL")
            << "\n"

            << "Overall Validation: "
            << (allPassed ? "PASS" : "FAIL")
            << "\n";

        std::cout
            << "NOTE: Synthetic CPU workload; "
            << "pool reused across runs.\n"

            << "Construction and shutdown are excluded "
            << "from mean speedup.\n";

        return allPassed ? 0 : 1;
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