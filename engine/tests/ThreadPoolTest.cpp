#include "optimization/ThreadPool.hpp"

#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>
#include <string>

using namespace orbit;
using namespace std::chrono_literals;

// 예외 발생 검증 함수
template<class E, class F>
bool rejects(F&& action)
{
    try
    {
        action();
    }
    catch (const E&)
    {
        return true;
    }

    return false;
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
        // 1. 잘못된 Worker 개수 거부
        // --------------------------------

        check(
            "INVALID WORKER COUNT",
            rejects<std::invalid_argument>(
                []
                {
                    ThreadPool pool(0);
                }
            ) &&
            rejects<std::invalid_argument>(
                []
                {
                    ThreadPool pool(
                        ThreadPool::MaxWorkers + 1
                    );
                }
            )
        );

        // --------------------------------
        // 2. Worker 생성
        // --------------------------------

        ThreadPool pool(4);

        check(
            "WORKER COUNT",
            pool.getStatistics().workerCount == 4
        );

        // --------------------------------
        // 3. 반환값 전달
        // --------------------------------

        check(
            "RETURN VALUE",
            pool.submit(
                []
                {
                    return 42;
                }
            ).get() == 42
        );

        // --------------------------------
        // 4. 여러 인자 전달
        // --------------------------------

        check(
            "MULTIPLE ARGUMENTS",
            pool.submit(
                [](int a, int b)
                {
                    return a + b;
                },
                10,
                20
            ).get() == 30
        );

        // --------------------------------
        // 5. void 반환 및 참조 전달
        // --------------------------------

        int value = 0;

        pool.submit(
            [](int& v)
            {
                v = 7;
            },
            std::ref(value)
        ).get();

        check(
            "VOID AND REFERENCE",
            value == 7
        );

        // --------------------------------
        // 6. 이동 전용 인자 전달
        // --------------------------------

        check(
            "MOVE ONLY ARGUMENT",
            pool.submit(
                [](std::unique_ptr<int> p)
                {
                    return *p;
                },
                std::make_unique<int>(99)
            ).get() == 99
        );

        // --------------------------------
        // 7. 이동 전용 Callable
        // --------------------------------

        check(
            "MOVE ONLY CALLABLE",
            pool.submit(
                [p = std::make_unique<int>(11)]
                {
                    return *p;
                }
            ).get() == 11
        );

        // --------------------------------
        // 8. 작업 예외 전달
        // --------------------------------

        auto bad = pool.submit(
            []() -> int
            {
                throw std::runtime_error(
                    "task error"
                );
            }
        );

        check(
            "EXCEPTION PROPAGATION",
            rejects<std::runtime_error>(
                [&]
                {
                    bad.get();
                }
            )
        );

        // --------------------------------
        // 9. 예외 이후 정상 실행
        // --------------------------------

        check(
            "POOL SURVIVES EXCEPTION",
            pool.submit(
                []
                {
                    return 8;
                }
            ).get() == 8
        );

        // --------------------------------
        // 10. 실제 동시 실행 검증
        // --------------------------------

        std::promise<void> release;

        auto gate =
            release.get_future().share();

        std::promise<void> startedA;
        std::promise<void> startedB;

        auto readyA = startedA.get_future();
        auto readyB = startedB.get_future();

        auto a = pool.submit(
            [&]
            {
                startedA.set_value();

                gate.wait();
            }
        );

        auto b = pool.submit(
            [&]
            {
                startedB.set_value();

                gate.wait();
            }
        );

        // 두 작업이 모두 시작되었는지 확인
        const bool concurrent =
            readyA.wait_for(5s) ==
                std::future_status::ready &&
            readyB.wait_for(5s) ==
                std::future_status::ready;

        const auto busy =
            pool.getStatistics();

        // 대기 중인 두 작업을 모두 해제
        release.set_value();

        a.get();
        b.get();

        check(
            "CONCURRENT WORKERS",
            concurrent &&
            busy.active >= 2 &&
            busy.peakActive >= 2
        );

        // --------------------------------
        // 11. 여러 Producer의 작업 등록
        // --------------------------------

        std::atomic<int> count{0};

        auto produce = [&]
        {
            std::vector<std::future<void>>
                results;

            for (int i = 0; i < 100; ++i)
            {
                results.push_back(
                    pool.submit(
                        [&]
                        {
                            ++count;
                        }
                    )
                );
            }

            for (auto& result : results)
            {
                result.get();
            }
        };

        auto producerA =
            std::async(
                std::launch::async,
                produce
            );

        auto producerB =
            std::async(
                std::launch::async,
                produce
            );

        producerA.get();
        producerB.get();

        check(
            "CONCURRENT SUBMISSION",
            count == 200
        );

        // --------------------------------
        // 12. Idle 상태 통계 검증
        // --------------------------------

        pool.waitIdle();

        const auto idle =
            pool.getStatistics();

        check(
            "IDLE ACCOUNTING",
            idle.active == 0 &&
            idle.queued == 0 &&
            idle.submitted == idle.completed &&
            idle.peakActive <= 4
        );

        // --------------------------------
        // 13. Worker 내부의 waitIdle 거부
        // --------------------------------

        check(
            "WORKER WAIT REJECTED",
            pool.submit(
                [&]
                {
                    return rejects<std::logic_error>(
                        [&]
                        {
                            pool.waitIdle();
                        }
                    );
                }
            ).get()
        );

        // --------------------------------
        // 14. Worker 내부의 shutdown 거부
        // --------------------------------

        check(
            "WORKER SHUTDOWN REJECTED",
            pool.submit(
                [&]
                {
                    return rejects<std::logic_error>(
                        [&]
                        {
                            pool.shutdown();
                        }
                    );
                }
            ).get()
        );

        // --------------------------------
        // 15. Graceful Shutdown
        // --------------------------------

        std::vector<std::future<int>>
            pending;

        for (int i = 0; i < 100; ++i)
        {
            pending.push_back(
                pool.submit(
                    [i]
                    {
                        return i;
                    }
                )
            );
        }

        pool.shutdown();

        bool drained = true;

        for (int i = 0; i < 100; ++i)
        {
            if (pending[
                    static_cast<std::size_t>(i)
                ].get() != i)
            {
                drained = false;
            }
        }

        const auto closed =
            pool.getStatistics();

        check(
            "GRACEFUL SHUTDOWN",
            drained &&
            !closed.accepting &&
            closed.queued == 0 &&
            closed.active == 0 &&
            closed.submitted == closed.completed
        );

        // --------------------------------
        // 16. 종료 이후 작업 등록 거부
        // --------------------------------

        check(
            "SUBMIT AFTER SHUTDOWN",
            rejects<std::runtime_error>(
                [&]
                {
                    pool.submit([] {});
                }
            )
        );

        // --------------------------------
        // 17. 중복 종료 요청 검증
        // --------------------------------

        pool.shutdown();

        check(
            "REPEATED SHUTDOWN",
            !pool.getStatistics().accepting
        );

        // --------------------------------
        // 18. 소멸 시 작업 처리 검증
        // --------------------------------

        std::future<int> saved;

        {
            ThreadPool temporary(1);

            saved = temporary.submit(
                []
                {
                    return 123;
                }
            );
        }

        check(
            "DESTRUCTOR DRAINS TASKS",
            saved.get() == 123
        );

        // --------------------------------
        // 19. 최종 결과 출력
        // --------------------------------

        std::cout
            << "\nSubmitted: "
            << closed.submitted << "\n"

            << "Completed: "
            << closed.completed << "\n"

            << "Peak Active: "
            << closed.peakActive << "\n"

            << "Peak Queued: "
            << closed.peakQueued << "\n"

            << "\nPassed: "
            << passed << " / " << total
            << "\n";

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